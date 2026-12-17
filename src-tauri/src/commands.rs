//! IPC command layer. Every command validates its input, touches the shared
//! state and maps failures to structured `IpcError` values.

use std::sync::MutexGuard;

use rditto_core::clip_format::{FormatMap, FORMAT_TEXT, FORMAT_UNICODE_TEXT};
use rditto_core::{
    apply_capture_filter, CaptureFilterOptions, ClipFilter, ClipRepository, ConfigStore,
    RepositoryStats, SearchOptions,
};
use tauri::{AppHandle, Emitter, Manager, State};

use crate::dto::{
    detail, summaries, CapabilityDto, ClipDetailDto, ClipFilterDto, ClipSummaryDto, IpcError,
    IpcResult, SearchModeDto, SettingsSnapshotDto,
};
use crate::state::AppState;

fn lock_repo(state: &AppState) -> IpcResult<MutexGuard<'_, ClipRepository>> {
    state
        .repository
        .lock()
        .map_err(|_| IpcError::new("state", "数据库状态已损坏，请重启 RDitto"))
}

fn lock_config(state: &AppState) -> IpcResult<MutexGuard<'_, ConfigStore>> {
    state
        .config
        .lock()
        .map_err(|_| IpcError::new("state", "配置状态已损坏，请重启 RDitto"))
}

fn to_filter(filter: &ClipFilterDto) -> ClipFilter {
    ClipFilter {
        parent_id: filter.parent_id,
        include_groups: filter.include_groups,
        limit: filter.limit,
    }
}

#[tauri::command]
pub fn list_clips(
    state: State<'_, AppState>,
    filter: ClipFilterDto,
) -> IpcResult<Vec<ClipSummaryDto>> {
    let repository = lock_repo(&state)?;
    let clips = repository.clips(&to_filter(&filter))?;
    Ok(summaries(&clips))
}

#[tauri::command]
pub fn search_clips(
    state: State<'_, AppState>,
    query: String,
    mode: SearchModeDto,
    case_sensitive: bool,
    filter: ClipFilterDto,
) -> IpcResult<Vec<ClipSummaryDto>> {
    let repository = lock_repo(&state)?;
    let options = SearchOptions {
        query,
        mode: mode.into(),
        case_sensitive,
    };
    let clips = repository.search(&options, &to_filter(&filter))?;
    Ok(summaries(&clips))
}

#[tauri::command]
pub fn get_clip(state: State<'_, AppState>, id: i64) -> IpcResult<Option<ClipDetailDto>> {
    let repository = lock_repo(&state)?;
    Ok(repository.clip_by_id(id)?.as_ref().map(detail))
}

#[tauri::command]
pub fn copy_clip(state: State<'_, AppState>, id: i64) -> IpcResult<()> {
    let repository = lock_repo(&state)?;
    let clip = repository
        .clip_by_id(id)?
        .ok_or_else(|| IpcError::new("not-found", format!("记录 {id} 不存在")))?;
    let formats = clip.format_map();
    if !crate::write_clipboard(&formats) {
        return Err(IpcError::new("clipboard", "写入剪贴板失败"));
    }
    let _ = repository.touch_clip(id);
    Ok(())
}

#[tauri::command]
pub fn paste_clip(
    app: AppHandle,
    state: State<'_, AppState>,
    id: i64,
    plain_text: bool,
) -> IpcResult<()> {
    let (formats, auto_paste) = {
        let repository = lock_repo(&state)?;
        let clip = repository
            .clip_by_id(id)?
            .ok_or_else(|| IpcError::new("not-found", format!("记录 {id} 不存在")))?;
        let mut formats = clip.format_map();
        if plain_text {
            formats.retain(|name, _| name == FORMAT_UNICODE_TEXT || name == FORMAT_TEXT);
        }
        let auto_paste = lock_config(&state)?.get_bool("QuickPaste", "AutoPaste", true);
        (formats, auto_paste)
    };

    if !crate::write_clipboard(&formats) {
        return Err(IpcError::new("clipboard", "写入剪贴板失败"));
    }

    {
        let repository = lock_repo(&state)?;
        let _ = repository.mark_pasted(id);
        let _ = repository.touch_clip(id);
    }

    if let Some(window) = app.get_webview_window("quickpaste") {
        let _ = window.hide();
    }

    if auto_paste {
        crate::paste_into_foreground();
    }

    let _ = app.emit("clips-changed", ());
    Ok(())
}

#[tauri::command]
pub fn delete_clip(state: State<'_, AppState>, id: i64) -> IpcResult<bool> {
    let repository = lock_repo(&state)?;
    Ok(repository.delete_clip(id)?)
}

#[tauri::command]
pub fn delete_all_clips(state: State<'_, AppState>) -> IpcResult<i64> {
    let repository = lock_repo(&state)?;
    Ok(repository.delete_all_clips()?)
}

#[tauri::command]
pub fn set_pinned(state: State<'_, AppState>, id: i64, pinned: bool) -> IpcResult<bool> {
    let repository = lock_repo(&state)?;
    Ok(repository.set_pinned(id, pinned)?)
}

#[tauri::command]
pub fn create_group(state: State<'_, AppState>, name: String, parent_id: i64) -> IpcResult<i64> {
    let trimmed = name.trim();
    if trimmed.is_empty() {
        return Err(IpcError::new("invalid-argument", "分组名称不能为空"));
    }
    let repository = lock_repo(&state)?;
    Ok(repository.create_group(trimmed, parent_id)?)
}

#[tauri::command]
pub fn rename_group(state: State<'_, AppState>, id: i64, name: String) -> IpcResult<bool> {
    let trimmed = name.trim();
    if trimmed.is_empty() {
        return Err(IpcError::new("invalid-argument", "分组名称不能为空"));
    }
    let repository = lock_repo(&state)?;
    Ok(repository.rename_group(id, trimmed)?)
}

#[tauri::command]
pub fn move_clip_to_group(
    state: State<'_, AppState>,
    clip_id: i64,
    group_id: i64,
) -> IpcResult<bool> {
    let repository = lock_repo(&state)?;
    Ok(repository.move_clip_to_group(clip_id, group_id)?)
}

#[tauri::command]
pub fn repository_stats(state: State<'_, AppState>) -> IpcResult<RepositoryStats> {
    let repository = lock_repo(&state)?;
    Ok(repository.stats()?)
}

#[tauri::command]
pub fn capabilities() -> Vec<CapabilityDto> {
    platform_capabilities()
}

#[derive(serde::Serialize)]
#[serde(rename_all = "camelCase")]
pub struct StartupStatusDto {
    pub db_path: String,
    pub warning: Option<String>,
}

#[tauri::command]
pub fn startup_status(state: State<'_, AppState>) -> StartupStatusDto {
    let warning = state
        .startup_warning
        .lock()
        .ok()
        .and_then(|warning| warning.clone());
    StartupStatusDto {
        db_path: state.db_path.display().to_string(),
        warning,
    }
}

#[tauri::command]
pub fn settings(state: State<'_, AppState>) -> IpcResult<SettingsSnapshotDto> {
    let config = lock_config(&state)?;
    let mut values = std::collections::BTreeMap::new();
    for (section, entries) in config.sections() {
        for (key, value) in entries {
            values.insert(format!("{section}/{key}"), value.clone());
        }
    }
    Ok(SettingsSnapshotDto { values })
}

#[tauri::command]
pub fn set_setting(
    app: AppHandle,
    state: State<'_, AppState>,
    section: String,
    key: String,
    value: String,
) -> IpcResult<()> {
    if section.trim().is_empty() || key.trim().is_empty() {
        return Err(IpcError::new("invalid-argument", "配置节与键不能为空"));
    }
    {
        let mut config = lock_config(&state)?;
        config.set_string(section.trim(), key.trim(), &value);
        config.save()?;
    }
    if section.eq_ignore_ascii_case("QuickPaste") && key.eq_ignore_ascii_case("Hotkey") {
        crate::apply_quick_paste_hotkey(&app);
    }
    Ok(())
}

/// Captures the current clipboard content right now (tray menu / manual refresh).
#[tauri::command]
pub fn capture_clipboard(app: AppHandle) -> IpcResult<i64> {
    let formats = crate::read_clipboard();
    if formats.is_empty() {
        return Err(IpcError::new("clipboard", "剪贴板为空或无法读取"));
    }
    let source = crate::foreground_app();
    match capture_formats(&app, formats, &source)? {
        Some(id) => Ok(id),
        None => Err(IpcError::new("filtered", "剪贴板内容被采集规则忽略")),
    }
}

#[tauri::command]
pub fn set_monitoring(state: State<'_, AppState>, enabled: bool) -> bool {
    state.set_monitoring(enabled);
    state.is_monitoring()
}

#[tauri::command]
pub fn hide_quick_paste(app: AppHandle) {
    if let Some(window) = app.get_webview_window("quickpaste") {
        let _ = window.hide();
    }
}

#[tauri::command]
pub fn show_main_window(app: AppHandle) {
    crate::show_main(&app);
}

pub(crate) fn platform_capabilities() -> Vec<CapabilityDto> {
    vec![
        CapabilityDto {
            name: "clipboard",
            supported: cfg!(windows),
            note: if cfg!(windows) {
                "Win32 剪贴板监听，保留所有已注册格式".to_string()
            } else {
                "当前平台尚未实现剪贴板后端".to_string()
            },
        },
        CapabilityDto {
            name: "hotkey",
            supported: true,
            note: "全局热键由 tauri-plugin-global-shortcut 提供".to_string(),
        },
        CapabilityDto {
            name: "paste",
            supported: cfg!(windows),
            note: if cfg!(windows) {
                "SendInput 模拟 Ctrl+V".to_string()
            } else {
                "当前平台尚未实现输入注入".to_string()
            },
        },
        CapabilityDto {
            name: "tray",
            supported: true,
            note: "系统托盘菜单".to_string(),
        },
        CapabilityDto {
            name: "autostart",
            supported: true,
            note: "登录自启由 tauri-plugin-autostart 提供".to_string(),
        },
        CapabilityDto {
            name: "secretStore",
            supported: true,
            note: "受限权限 JSON 文件（DPAPI 加密待接入）".to_string(),
        },
    ]
}

/// Adds filtered clipboard formats to the history and broadcasts the change.
pub(crate) fn capture_formats(
    app: &AppHandle,
    formats: FormatMap,
    source_app: &str,
) -> IpcResult<Option<i64>> {
    let state = app.state::<AppState>();

    let (filter_options, max_clips, max_total_bytes) = {
        let config = lock_config(&state)?;
        (
            CaptureFilterOptions::from_config_strings(
                &config.get_string("Capture", "IgnoredFormats", ""),
                &config.get_string("Capture", "IgnoredApps", ""),
                config.get_int("Capture", "MaxBytes", 0) as i64,
            ),
            config.get_int("General", "MaxClips", 0) as i64,
            config.get_int("General", "MaxTotalBytes", 0) as i64,
        )
    };

    let filtered = apply_capture_filter(&formats, source_app, &filter_options);
    if filtered.is_empty() {
        return Ok(None);
    }

    let repository = lock_repo(&state)?;
    let id = repository.add_content(&filtered, 0, true)?;
    let _ = repository.prune(max_clips, max_total_bytes);
    drop(repository);

    let _ = app.emit("clips-changed", ());
    Ok(Some(id))
}

/// Entry point used by the clipboard monitor thread and the tray menu.
pub(crate) fn capture_current(app: &AppHandle) -> IpcResult<Option<i64>> {
    let state = app.state::<AppState>();
    if !state.is_monitoring() {
        return Ok(None);
    }
    let formats = crate::read_clipboard();
    if formats.is_empty() {
        return Ok(None);
    }
    let source = crate::foreground_app();
    capture_formats(app, formats, &source)
}
