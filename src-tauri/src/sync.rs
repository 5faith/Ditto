//! One-way LAN history sync.
//!
//! The machine that has `Sync/Enabled` set runs a tiny HTTP server on
//! `Sync/Port` and exposes its clipboard history as JSON. The other machine
//! enters `host:port` in the settings dialog and pulls everything; records are
//! imported with their original date and identical entries are skipped.
//!
//! Deliberately minimal: no device discovery, no bidirectional merge, no
//! authentication beyond the fact that both machines share a LAN.

use std::io::{Read, Write};
use std::net::{SocketAddr, TcpListener, TcpStream, UdpSocket};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use std::time::Duration;

use rditto_core::{Clip, ClipFormat};
use serde::{Deserialize, Serialize};
use tauri::{AppHandle, Emitter, Manager};

use crate::base64;
use crate::dto::IpcResult;
use crate::state::AppState;

pub const DEFAULT_PORT: u16 = 8848;
/// 心跳间隔（秒），界面可在 1–60 之间调整。
pub const DEFAULT_INTERVAL: u64 = 3;
const PAGE_SIZE: u32 = 50;
const IO_TIMEOUT: Duration = Duration::from_secs(10);
const IDLE_POLL: Duration = Duration::from_millis(120);

/// Wire format: format payloads travel base64 encoded so the JSON stays text.
#[derive(Debug, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
struct SyncFormat {
    name: String,
    data: String,
}

#[derive(Debug, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
struct SyncClip {
    date: i64,
    text: String,
    quick_paste_text: String,
    crc: u32,
    formats: Vec<SyncFormat>,
}

impl SyncClip {
    fn from_clip(clip: &Clip) -> Self {
        Self {
            date: clip.date,
            text: clip.text.clone(),
            quick_paste_text: clip.quick_paste_text.clone(),
            crc: clip.crc,
            formats: clip
                .formats
                .iter()
                .map(|format| SyncFormat {
                    name: format.name.clone(),
                    data: base64::encode(&format.data),
                })
                .collect(),
        }
    }

    fn into_clip(self) -> Clip {
        Clip {
            date: self.date,
            text: self.text,
            quick_paste_text: self.quick_paste_text,
            crc: self.crc,
            formats: self
                .formats
                .into_iter()
                .map(|format| ClipFormat {
                    name: format.name,
                    data: base64::decode(&format.data),
                })
                .collect(),
            ..Clip::default()
        }
    }
}

#[derive(Debug, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
struct SyncPage {
    /// Total clips the peer holds for the requested `since` value.
    total: i64,
    clips: Vec<SyncClip>,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SyncStatusDto {
    pub running: bool,
    pub port: u16,
    /// `host:port` values another machine can paste into its settings.
    pub addresses: Vec<String>,
    pub error: Option<String>,
    /// 自动（心跳）拉取是否在跑。
    pub auto_enabled: bool,
    pub peer: String,
    pub interval_secs: u32,
    /// 最近一次自动同步的时间（epoch ms，0 表示还没同步过）。
    pub last_sync: i64,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SyncResultDto {
    pub imported: i64,
    pub skipped: i64,
    pub total: i64,
}

struct ServerHandle {
    stop: Arc<AtomicBool>,
    port: u16,
}

struct AutoHandle {
    stop: Arc<AtomicBool>,
}

/// Managed through Tauri so the server and the heartbeat loop outlive the
/// settings dialog.
#[derive(Default)]
pub struct SyncState {
    server: Mutex<Option<ServerHandle>>,
    auto: Mutex<Option<AutoHandle>>,
    /// 最近一次自动拉取的时间（epoch ms）。
    last_sync: Mutex<i64>,
    /// 已同步到的记录时间，心跳只拉比它更新的记录。
    cursor: Mutex<i64>,
    /// Last failure that the UI should surface (e.g. port already in use).
    error: Mutex<Option<String>>,
}

fn configured_port(app: &AppHandle) -> u16 {
    config_string(app, "Port", &DEFAULT_PORT.to_string())
        .trim()
        .parse::<u16>()
        .ok()
        .filter(|port| *port > 0)
        .unwrap_or(DEFAULT_PORT)
}

fn config_string(app: &AppHandle, key: &str, fallback: &str) -> String {
    app.state::<AppState>()
        .config
        .lock()
        .ok()
        .map(|config| config.get_string("Sync", key, fallback))
        .unwrap_or_else(|| fallback.to_string())
}

fn config_bool(app: &AppHandle, key: &str, fallback: bool) -> bool {
    app.state::<AppState>()
        .config
        .lock()
        .map(|config| config.get_bool("Sync", key, fallback))
        .unwrap_or(fallback)
}

fn config_secs(app: &AppHandle) -> u64 {
    config_string(app, "Interval", &DEFAULT_INTERVAL.to_string())
        .trim()
        .parse::<u64>()
        .unwrap_or(DEFAULT_INTERVAL)
        .clamp(1, 60)
}

fn set_error(app: &AppHandle, message: Option<String>) {
    if let Ok(mut error) = app.state::<SyncState>().error.lock() {
        *error = message;
    }
}

/// Most likely LAN address of this machine, discovered without sending packets
/// (a UDP `connect` only selects a route). Falls back to loopback so the hint
/// in the settings dialog is never empty.
fn local_addresses(port: u16) -> Vec<String> {
    let mut addresses = Vec::new();
    if let Ok(socket) = UdpSocket::bind("0.0.0.0:0") {
        if socket.connect("8.8.8.8:80").is_ok() {
            if let Ok(local) = socket.local_addr() {
                let ip = local.ip();
                if !ip.is_loopback() && !ip.is_unspecified() {
                    addresses.push(format!("{ip}:{port}"));
                }
            }
        }
    }
    if addresses.is_empty() {
        addresses.push(format!("127.0.0.1:{port}"));
    }
    addresses
}

pub fn status(app: &AppHandle) -> SyncStatusDto {
    let state = app.state::<SyncState>();
    let running = state
        .server
        .lock()
        .ok()
        .and_then(|server| server.as_ref().map(|handle| handle.port));
    let port = running.unwrap_or_else(|| configured_port(app));
    let error = state.error.lock().ok().and_then(|error| error.clone());
    let last_sync = state.last_sync.lock().map(|value| *value).unwrap_or(0);
    SyncStatusDto {
        running: running.is_some(),
        port,
        addresses: local_addresses(port),
        error,
        auto_enabled: state
            .auto
            .lock()
            .map(|auto| auto.is_some())
            .unwrap_or(false),
        peer: config_string(app, "Peer", ""),
        interval_secs: config_secs(app) as u32,
        last_sync,
    }
}

pub fn start(app: &AppHandle) -> IpcResult<SyncStatusDto> {
    let port = configured_port(app);
    let state = app.state::<SyncState>();
    let running_port = state
        .server
        .lock()
        .ok()
        .and_then(|server| server.as_ref().map(|handle| handle.port));
    if running_port == Some(port) {
        return Ok(status(app));
    }
    if running_port.is_some() {
        stop(app)?;
    }

    let listener = TcpListener::bind(("0.0.0.0", port)).map_err(|error| {
        let message = format!("无法监听端口 {port}：{error}");
        set_error(app, Some(message.clone()));
        crate::dto::IpcError::new("sync-server", message)
    })?;
    let _ = listener.set_nonblocking(true);

    let stop = Arc::new(AtomicBool::new(false));
    let thread_stop = Arc::clone(&stop);
    let thread_app = app.clone();
    std::thread::Builder::new()
        .name("rditto-sync".into())
        .spawn(move || serve(&thread_app, listener, thread_stop))
        .map_err(|error| {
            crate::dto::IpcError::new("sync-server", format!("无法启动同步线程：{error}"))
        })?;

    if let Ok(mut server) = state.server.lock() {
        *server = Some(ServerHandle { stop, port });
    }
    set_error(app, None);
    Ok(status(app))
}

pub fn stop(app: &AppHandle) -> IpcResult<SyncStatusDto> {
    let state = app.state::<SyncState>();
    let handle = state
        .server
        .lock()
        .ok()
        .and_then(|mut server| server.take());
    if let Some(handle) = handle {
        // The accept loop wakes up on its own within `IDLE_POLL`.
        handle.stop.store(true, Ordering::Relaxed);
    }
    Ok(status(app))
}

/// Starts the server at boot when `Sync/Enabled` is already 1, and the heartbeat
/// loop when `Sync/AutoEnabled` is on.
pub fn start_if_enabled(app: &AppHandle) {
    let enabled = app
        .state::<AppState>()
        .config
        .lock()
        .map(|config| config.get_bool("Sync", "Enabled", false))
        .unwrap_or(false);
    if enabled {
        let _ = start(app);
    }
    restart_auto(app);
}

fn serve(app: &AppHandle, listener: TcpListener, stop: Arc<AtomicBool>) {
    while !stop.load(Ordering::Relaxed) {
        match listener.accept() {
            Ok((stream, _peer)) => {
                let _ = handle_connection(app, stream);
            }
            Err(error) if error.kind() == std::io::ErrorKind::WouldBlock => {
                std::thread::sleep(IDLE_POLL);
            }
            Err(_) => break,
        }
    }
}

fn handle_connection(app: &AppHandle, mut stream: TcpStream) -> std::io::Result<()> {
    // Windows lets accepted sockets inherit the listener's non-blocking mode.
    let _ = stream.set_nonblocking(false);
    let _ = stream.set_read_timeout(Some(Duration::from_secs(5)));
    let request = read_request(&mut stream);
    let (status_line, body) = match parse_query(&request) {
        Some(query) => match export_page(app, &query) {
            Ok(page) => (
                "200 OK",
                serde_json::to_string(&page)
                    .unwrap_or_else(|_| "{\"total\":0,\"clips\":[]}".into()),
            ),
            Err(error) => (
                "500 Internal Server Error",
                format!("{{\"error\":{}}}", json_string(&error.message)),
            ),
        },
        None => (
            "400 Bad Request",
            "{\"error\":\"expected GET /clips\"}".to_string(),
        ),
    };

    let response = format!(
        "HTTP/1.1 {status_line}\r\nContent-Type: application/json; charset=utf-8\r\n\
         Content-Length: {}\r\nConnection: close\r\n\r\n{body}",
        body.len()
    );
    stream.write_all(response.as_bytes())?;
    stream.flush()
}

fn json_string(value: &str) -> String {
    serde_json::to_string(value).unwrap_or_else(|_| "\"sync error\"".to_string())
}

struct Query {
    since: i64,
    offset: u32,
    limit: u32,
}

fn parse_query(request: &str) -> Option<Query> {
    let mut parts = request.lines().next()?.split_whitespace();
    if !parts.next()?.eq_ignore_ascii_case("GET") {
        return None;
    }
    let target = parts.next()?;
    let (path, query) = target.split_once('?').unwrap_or((target, ""));
    if path != "/clips" {
        return None;
    }

    let mut parsed = Query {
        since: 0,
        offset: 0,
        limit: PAGE_SIZE,
    };
    for pair in query.split('&') {
        let Some((key, value)) = pair.split_once('=') else {
            continue;
        };
        match key {
            "since" => parsed.since = value.parse().unwrap_or(0),
            "offset" => parsed.offset = value.parse().unwrap_or(0),
            "limit" => parsed.limit = value.parse::<u32>().unwrap_or(PAGE_SIZE).clamp(1, 500),
            _ => {}
        }
    }
    Some(parsed)
}

fn export_page(app: &AppHandle, query: &Query) -> IpcResult<SyncPage> {
    let state = app.state::<AppState>();
    let repository = state
        .repository
        .lock()
        .map_err(|_| crate::dto::IpcError::new("state", "数据库状态已损坏，请重启 RDitto"))?;
    let total = repository.sync_count(query.since)?;
    let clips = repository.sync_page(query.since, query.offset, query.limit)?;
    Ok(SyncPage {
        total,
        clips: clips.iter().map(SyncClip::from_clip).collect(),
    })
}

fn read_request(stream: &mut TcpStream) -> String {
    const MAX_BYTES: usize = 8 * 1024;
    let mut buffer = Vec::new();
    let mut chunk = [0u8; 1024];
    while buffer.len() < MAX_BYTES {
        match stream.read(&mut chunk) {
            Ok(0) => break,
            Ok(read) => {
                buffer.extend_from_slice(&chunk[..read]);
                if buffer.windows(4).any(|window| window == b"\r\n\r\n") {
                    break;
                }
            }
            Err(_) => break,
        }
    }
    String::from_utf8_lossy(&buffer).into_owned()
}

/// Turns `192.168.1.20`, `192.168.1.20:8848` or `http://192.168.1.20:8848/`
/// into a socket address, defaulting to `fallback_port`.
fn parse_peer(address: &str, fallback_port: u16) -> Result<SocketAddr, String> {
    let trimmed = address.trim().trim_end_matches('/');
    let trimmed = trimmed
        .strip_prefix("http://")
        .or_else(|| trimmed.strip_prefix("https://"))
        .unwrap_or(trimmed);
    if trimmed.is_empty() {
        return Err("请输入其他设备的 IP:端口".to_string());
    }
    let candidate = if trimmed.contains(':') {
        trimmed.to_string()
    } else {
        format!("{trimmed}:{fallback_port}")
    };
    candidate
        .parse::<SocketAddr>()
        .map_err(|_| format!("无法识别地址 {address}，请使用 IP:端口 的形式"))
}

fn fetch_page(peer: SocketAddr, since: i64, offset: u32, limit: u32) -> IpcResult<SyncPage> {
    let mut stream = TcpStream::connect_timeout(&peer, IO_TIMEOUT)
        .map_err(|error| crate::dto::IpcError::new("sync", format!("无法连接 {peer}：{error}")))?;
    let _ = stream.set_read_timeout(Some(IO_TIMEOUT));
    let _ = stream.set_write_timeout(Some(IO_TIMEOUT));

    let request = format!(
        "GET /clips?since={since}&offset={offset}&limit={limit} HTTP/1.1\r\n\
         Host: {peer}\r\nAccept: application/json\r\nConnection: close\r\n\r\n"
    );
    stream
        .write_all(request.as_bytes())
        .map_err(|error| crate::dto::IpcError::new("sync", format!("发送请求失败：{error}")))?;

    let mut raw = Vec::new();
    stream
        .read_to_end(&mut raw)
        .map_err(|error| crate::dto::IpcError::new("sync", format!("读取响应失败：{error}")))?;
    let response = String::from_utf8_lossy(&raw);
    let Some((head, body)) = response.split_once("\r\n\r\n") else {
        return Err(crate::dto::IpcError::new("sync", "对端返回了无效响应"));
    };
    let status_line = head.lines().next().unwrap_or_default();
    if !status_line.contains(" 200 ") {
        return Err(crate::dto::IpcError::new(
            "sync",
            format!("对端返回 {status_line}"),
        ));
    }
    serde_json::from_str(body)
        .map_err(|error| crate::dto::IpcError::new("sync", format!("解析同步数据失败：{error}")))
}

/// Pulls the whole history from `address` and imports whatever is new. Used by
/// the explicit "sync now" button; duplicates are skipped by the importer.
pub fn pull(app: &AppHandle, address: &str) -> IpcResult<SyncResultDto> {
    pull_since(app, address, 0)
}

fn now_ms() -> i64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|duration| duration.as_millis() as i64)
        .unwrap_or(0)
}

/// 已同步到的时间点；第一次心跳从本地最新记录开始，避免每次重放整库。
fn current_cursor(app: &AppHandle) -> i64 {
    let state = app.state::<SyncState>();
    if let Ok(cursor) = state.cursor.lock() {
        if *cursor > 0 {
            return *cursor;
        }
    }
    let newest = app
        .state::<AppState>()
        .repository
        .lock()
        .ok()
        .and_then(|repository| repository.stats().ok())
        .map(|stats| stats.newest_date)
        .unwrap_or(0);
    if let Ok(mut cursor) = state.cursor.lock() {
        *cursor = newest;
    }
    newest
}

fn pull_since(app: &AppHandle, address: &str, since: i64) -> IpcResult<SyncResultDto> {
    let peer = parse_peer(address, configured_port(app))
        .map_err(|message| crate::dto::IpcError::new("invalid-argument", message))?;

    let mut imported = 0i64;
    let mut skipped = 0i64;
    let mut cursor = since;
    let mut offset = 0u32;
    let mut page = fetch_page(peer, since, offset, PAGE_SIZE)?;
    let total = page.total;
    loop {
        let received = page.clips.len();
        if received > 0 {
            let state = app.state::<AppState>();
            let repository = state.repository.lock().map_err(|_| {
                crate::dto::IpcError::new("state", "数据库状态已损坏，请重启 RDitto")
            })?;
            for clip in page.clips {
                cursor = cursor.max(clip.date);
                if repository.import_clip(&clip.into_clip())?.is_some() {
                    imported += 1;
                } else {
                    skipped += 1;
                }
            }
        }
        offset += received as u32;
        if received == 0 || i64::from(offset) >= total {
            break;
        }
        page = fetch_page(peer, since, offset, PAGE_SIZE)?;
    }

    if imported > 0 {
        let _ = app.emit("clips-changed", ());
    }
    let state = app.state::<SyncState>();
    if let Ok(mut slot) = state.cursor.lock() {
        *slot = (*slot).max(cursor);
    }
    if let Ok(mut slot) = state.last_sync.lock() {
        *slot = now_ms();
    }
    set_error(app, None);
    Ok(SyncResultDto {
        imported,
        skipped,
        total,
    })
}

/// 按 `Sync/AutoEnabled` 启动或停止心跳拉取。设置变化时重新调用即可。
pub fn restart_auto(app: &AppHandle) -> SyncStatusDto {
    stop_auto(app);
    if !config_bool(app, "AutoEnabled", false) {
        return status(app);
    }
    if config_string(app, "Peer", "").trim().is_empty() {
        return status(app);
    }

    let stop = Arc::new(AtomicBool::new(false));
    let thread_stop = Arc::clone(&stop);
    let thread_app = app.clone();
    let spawned = std::thread::Builder::new()
        .name("rditto-sync-auto".into())
        .spawn(move || auto_loop(thread_app, thread_stop))
        .is_ok();
    if spawned {
        if let Ok(mut slot) = app.state::<SyncState>().auto.lock() {
            *slot = Some(AutoHandle { stop });
        }
    }
    status(app)
}

fn stop_auto(app: &AppHandle) {
    let handle = app
        .state::<SyncState>()
        .auto
        .lock()
        .ok()
        .and_then(|mut slot| slot.take());
    if let Some(handle) = handle {
        handle.stop.store(true, Ordering::Relaxed);
    }
}

fn auto_loop(app: AppHandle, stop: Arc<AtomicBool>) {
    loop {
        if stop.load(Ordering::Relaxed) {
            return;
        }
        let peer = config_string(&app, "Peer", "");
        if !peer.trim().is_empty() {
            let since = current_cursor(&app);
            if let Err(error) = pull_since(&app, &peer, since) {
                set_error(&app, Some(error.message));
            }
        }

        // 分片睡眠：关掉自动同步或改间隔时能立刻退出。
        let deadline = std::time::Instant::now() + Duration::from_secs(config_secs(&app));
        while std::time::Instant::now() < deadline {
            if stop.load(Ordering::Relaxed) {
                return;
            }
            std::thread::sleep(Duration::from_millis(150));
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_peer_addresses() {
        assert_eq!(
            parse_peer("192.168.1.20", 8848).unwrap().to_string(),
            "192.168.1.20:8848"
        );
        assert_eq!(
            parse_peer(" 192.168.1.20:9000 ", 8848).unwrap().to_string(),
            "192.168.1.20:9000"
        );
        assert_eq!(
            parse_peer("http://10.0.0.2:8848/", 8848)
                .unwrap()
                .to_string(),
            "10.0.0.2:8848"
        );
        assert!(parse_peer("example.com", 8848).is_err());
    }

    #[test]
    fn parses_request_query() {
        let query = parse_query("GET /clips?since=5&offset=10&limit=20 HTTP/1.1\r\n").unwrap();
        assert_eq!(query.since, 5);
        assert_eq!(query.offset, 10);
        assert_eq!(query.limit, 20);

        let defaults = parse_query("GET /clips HTTP/1.1\r\n").unwrap();
        assert_eq!(defaults.limit, PAGE_SIZE);

        assert!(parse_query("GET /nope HTTP/1.1\r\n").is_none());
        assert!(parse_query("POST /clips HTTP/1.1\r\n").is_none());
    }

    #[test]
    fn fetches_and_parses_a_page() {
        let listener = TcpListener::bind(("127.0.0.1", 0)).unwrap();
        let addr = listener.local_addr().unwrap();
        let server = std::thread::spawn(move || {
            let (mut stream, _) = listener.accept().unwrap();
            let request = read_request(&mut stream);
            assert!(request.starts_with("GET /clips?since=0&offset=0&limit=10"));
            let body = "{\"total\":1,\"clips\":[{\"date\":1700,\"text\":\"hi\",\
                        \"quickPasteText\":\"hi\",\"crc\":7,\"formats\":[]}]}";
            let response = format!(
                "HTTP/1.1 200 OK\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{body}",
                body.len()
            );
            stream.write_all(response.as_bytes()).unwrap();
        });

        let page = fetch_page(addr, 0, 0, 10).unwrap();
        assert_eq!(page.total, 1);
        assert_eq!(page.clips.len(), 1);
        assert_eq!(page.clips[0].text, "hi");
        server.join().unwrap();
    }

    #[test]
    fn clip_round_trips_through_wire_format() {
        let clip = Clip {
            date: 1_700_000_000_000,
            text: "hello 剪贴板".to_string(),
            quick_paste_text: "hello 剪贴板".to_string(),
            crc: 42,
            formats: vec![ClipFormat {
                name: "CF_UNICODETEXT".to_string(),
                data: vec![1, 2, 3, 250],
            }],
            ..Clip::default()
        };
        let wire = serde_json::to_string(&SyncClip::from_clip(&clip)).unwrap();
        let restored = serde_json::from_str::<SyncClip>(&wire).unwrap().into_clip();
        assert_eq!(restored.date, clip.date);
        assert_eq!(restored.text, clip.text);
        assert_eq!(restored.formats, clip.formats);
    }
}
