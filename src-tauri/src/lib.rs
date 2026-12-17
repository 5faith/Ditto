//! RDitto application shell: windows, tray, global hotkey, clipboard monitor and
//! the IPC command layer.

mod commands;
mod dto;
mod i18n;
mod state;
mod thumbnail;
#[cfg(windows)]
mod win32;

use std::str::FromStr;

use rditto_core::clip_format::FormatMap;
use rditto_platform::{HotkeySpec, MOD_ALT, MOD_CTRL, MOD_META, MOD_SHIFT};
use tauri::menu::{Menu, MenuItem, PredefinedMenuItem};
use tauri::tray::{MouseButton, MouseButtonState, TrayIconBuilder, TrayIconEvent};
use tauri::{AppHandle, Manager, WindowEvent};
use tauri_plugin_global_shortcut::{GlobalShortcutExt, ShortcutState};

use crate::state::AppState;

pub fn run() {
    tauri::Builder::default()
        .plugin(tauri_plugin_single_instance::init(|app, _args, _cwd| {
            show_main(app);
        }))
        .plugin(tauri_plugin_opener::init())
        .plugin(tauri_plugin_updater::Builder::new().build())
        .plugin(tauri_plugin_autostart::init(
            tauri_plugin_autostart::MacosLauncher::LaunchAgent,
            None,
        ))
        .plugin(
            tauri_plugin_global_shortcut::Builder::new()
                .with_handler(|app, _shortcut, event| {
                    if event.state() == ShortcutState::Pressed {
                        toggle_quick_paste(app);
                    }
                })
                .build(),
        )
        .manage(AppState::load())
        .invoke_handler(tauri::generate_handler![
            commands::list_clips,
            commands::search_clips,
            commands::get_clip,
            commands::clip_thumbnail,
            commands::copy_clip,
            commands::paste_clip,
            commands::delete_clip,
            commands::delete_all_clips,
            commands::set_pinned,
            commands::create_group,
            commands::rename_group,
            commands::move_clip_to_group,
            commands::repository_stats,
            commands::capabilities,
            commands::startup_status,
            commands::settings,
            commands::set_setting,
            commands::capture_clipboard,
            commands::set_monitoring,
            commands::hide_quick_paste,
            commands::show_main_window,
            commands::suspend_hotkeys,
            commands::resume_hotkeys,
            commands::set_quick_paste_hotkey,
            commands::check_for_update,
            commands::install_update,
            commands::list_themes,
            commands::load_theme,
            i18n::list_languages,
            i18n::load_language,
        ])
        .setup(|app| {
            setup_tray(app)?;
            start_clipboard_monitor(app.handle().clone());
            apply_quick_paste_hotkey(app.handle());
            apply_autostart(app.handle());
            // 启动即显示历史记录窗口；没有任何对话框，关掉窗口就回到托盘。
            show_main(app.handle());
            Ok(())
        })
        .on_window_event(|window, event| match event {
            WindowEvent::CloseRequested { api, .. } if window.label() == "main" => {
                api.prevent_close();
                let _ = window.hide();
            }
            WindowEvent::Focused(false) if window.label() == "quickpaste" => {
                let _ = window.hide();
            }
            _ => {}
        })
        .run(tauri::generate_context!())
        .expect("error while running RDitto");
}

/// Menu item handles kept so the tray follows `Appearance/Language` changes
/// without rebuilding the icon.
struct TrayMenu {
    open: MenuItem<tauri::Wry>,
    quick: MenuItem<tauri::Wry>,
    capture: MenuItem<tauri::Wry>,
    quit: MenuItem<tauri::Wry>,
}

struct TrayLabels {
    open: String,
    quick: String,
    capture: String,
    quit: String,
}

fn tray_labels(language: &str) -> TrayLabels {
    TrayLabels {
        open: i18n::translate(language, "tray.open"),
        quick: i18n::translate(language, "tray.quick"),
        capture: i18n::translate(language, "tray.capture"),
        quit: i18n::translate(language, "tray.quit"),
    }
}

pub(crate) fn current_language(app: &AppHandle) -> String {
    app.state::<AppState>()
        .config
        .lock()
        .map(|config| config.get_string("Appearance", "Language", "zh-CN"))
        .unwrap_or_else(|_| "zh-CN".to_string())
}

pub(crate) fn retranslate_tray(app: &AppHandle) {
    let Some(menu) = app.try_state::<TrayMenu>() else {
        return;
    };
    let labels = tray_labels(&current_language(app));
    let _ = menu.open.set_text(labels.open);
    let _ = menu.quick.set_text(labels.quick);
    let _ = menu.capture.set_text(labels.capture);
    let _ = menu.quit.set_text(labels.quit);
}

fn setup_tray(app: &mut tauri::App) -> tauri::Result<()> {
    let labels = tray_labels(&current_language(app.handle()));
    let open_item = MenuItem::with_id(app, "open", labels.open, true, None::<&str>)?;
    let quick_item = MenuItem::with_id(app, "quick", labels.quick, true, None::<&str>)?;
    let capture_item = MenuItem::with_id(app, "capture", labels.capture, true, None::<&str>)?;
    let separator = PredefinedMenuItem::separator(app)?;
    let quit_item = MenuItem::with_id(app, "quit", labels.quit, true, None::<&str>)?;
    let menu = Menu::with_items(
        app,
        &[
            &open_item,
            &quick_item,
            &capture_item,
            &separator,
            &quit_item,
        ],
    )?;
    app.manage(TrayMenu {
        open: open_item.clone(),
        quick: quick_item.clone(),
        capture: capture_item.clone(),
        quit: quit_item.clone(),
    });

    let mut builder = TrayIconBuilder::with_id("rditto-tray")
        .menu(&menu)
        .show_menu_on_left_click(false)
        .tooltip("RDitto")
        .on_menu_event(|app, event| match event.id.as_ref() {
            "open" => show_main(app),
            "quick" => toggle_quick_paste(app),
            "capture" => {
                if let Err(error) = commands::capture_current(app) {
                    eprintln!("RDitto: manual capture failed: {error:?}");
                }
            }
            "quit" => app.exit(0),
            _ => {}
        })
        .on_tray_icon_event(|tray, event| {
            if let TrayIconEvent::Click {
                button: MouseButton::Left,
                button_state: MouseButtonState::Up,
                ..
            } = event
            {
                show_main(tray.app_handle());
            }
        });

    if let Some(icon) = app.default_window_icon() {
        builder = builder.icon(icon.clone());
    }
    builder.build(app)?;
    Ok(())
}

fn start_clipboard_monitor(app: AppHandle) {
    #[cfg(windows)]
    {
        let handle = app;
        win32::monitor::spawn(move || {
            if let Err(error) = commands::capture_current(&handle) {
                eprintln!("RDitto: clipboard capture failed: {error:?}");
            }
        });
    }
    #[cfg(not(windows))]
    {
        let _ = app;
    }
}

pub(crate) fn show_main(app: &AppHandle) {
    if let Some(window) = app.get_webview_window("main") {
        let _ = window.show();
        let _ = window.unminimize();
        let _ = window.set_focus();
    }
}

pub(crate) fn toggle_quick_paste(app: &AppHandle) {
    let Some(window) = app.get_webview_window("quickpaste") else {
        return;
    };
    if window.is_visible().unwrap_or(false) {
        let _ = window.hide();
        return;
    }
    #[cfg(windows)]
    win32::input::remember_foreground();
    let _ = window.show();
    let _ = window.set_focus();
}

/// Applies the `General/AutoStart` flag to the OS login item so the checkbox
/// in the settings dialog really toggles autostart instead of only writing the INI.
pub(crate) fn apply_autostart(app: &AppHandle) {
    use tauri_plugin_autostart::ManagerExt;

    let enabled = app
        .state::<AppState>()
        .config
        .lock()
        .map(|config| config.get_bool("General", "AutoStart", false))
        .unwrap_or(false);

    let manager = app.autolaunch();
    if manager.is_enabled().unwrap_or(false) == enabled {
        return;
    }
    let _ = if enabled {
        manager.enable()
    } else {
        manager.disable()
    };
}

/// Re-registers the quick paste hotkey from `RDitto.ini`.
pub(crate) fn apply_quick_paste_hotkey(app: &AppHandle) -> bool {
    let state = app.state::<AppState>();
    let configured = state
        .config
        .lock()
        .map(|config| config.get_string("QuickPaste", "Hotkey", "Ctrl+`"))
        .unwrap_or_else(|_| "Ctrl+`".to_string());

    let spec =
        HotkeySpec::from_str(&configured).unwrap_or_else(|_| HotkeySpec::default_quick_paste());
    let Some(shortcut) = shortcut_string(&spec) else {
        return false;
    };

    let manager = app.global_shortcut();
    let _ = manager.unregister_all();
    manager.register(shortcut.as_str()).is_ok()
}

/// Translates the `RDitto.ini` hotkey text into the `global-hotkey` format.
fn shortcut_string(spec: &HotkeySpec) -> Option<String> {
    if !spec.valid() {
        return None;
    }
    let mut parts = Vec::new();
    if spec.has(MOD_CTRL) {
        parts.push("Control".to_string());
    }
    if spec.has(MOD_ALT) {
        parts.push("Alt".to_string());
    }
    if spec.has(MOD_SHIFT) {
        parts.push("Shift".to_string());
    }
    if spec.has(MOD_META) {
        parts.push("Super".to_string());
    }
    parts.push(key_code_name(&spec.key)?);
    Some(parts.join("+"))
}

fn key_code_name(key: &str) -> Option<String> {
    let upper = key.trim().to_ascii_uppercase();
    let named = match upper.as_str() {
        "`" | "BACKQUOTE" | "TILDE" => "Backquote",
        "-" | "MINUS" => "Minus",
        "=" | "EQUAL" => "Equal",
        "[" => "BracketLeft",
        "]" => "BracketRight",
        "\\" => "Backslash",
        ";" => "Semicolon",
        "'" => "Quote",
        "," => "Comma",
        "." => "Period",
        "/" => "Slash",
        "SPACE" | " " => "Space",
        "ENTER" | "RETURN" => "Enter",
        "TAB" => "Tab",
        "ESC" | "ESCAPE" => "Escape",
        "UP" | "ARROWUP" => "ArrowUp",
        "DOWN" | "ARROWDOWN" => "ArrowDown",
        "LEFT" | "ARROWLEFT" => "ArrowLeft",
        "RIGHT" | "ARROWRIGHT" => "ArrowRight",
        _ => {
            if upper.len() == 1 && upper.as_bytes()[0].is_ascii_alphabetic() {
                return Some(format!("Key{upper}"));
            }
            if upper.len() == 1 && upper.as_bytes()[0].is_ascii_digit() {
                return Some(format!("Digit{upper}"));
            }
            return Some(upper);
        }
    };
    Some(named.to_string())
}

pub(crate) fn read_clipboard() -> FormatMap {
    #[cfg(windows)]
    {
        win32::clipboard::read_clipboard()
    }
    #[cfg(not(windows))]
    {
        FormatMap::new()
    }
}

pub(crate) fn write_clipboard(formats: &FormatMap) -> bool {
    #[cfg(windows)]
    {
        win32::clipboard::write_clipboard(formats)
    }
    #[cfg(not(windows))]
    {
        let _ = formats;
        false
    }
}

pub(crate) fn paste_into_foreground() {
    #[cfg(windows)]
    {
        std::thread::sleep(std::time::Duration::from_millis(30));
        win32::input::restore_foreground();
        std::thread::sleep(std::time::Duration::from_millis(20));
        win32::input::send_paste();
    }
}

pub(crate) fn foreground_app() -> String {
    #[cfg(windows)]
    {
        win32::input::foreground_window().app_name
    }
    #[cfg(not(windows))]
    {
        String::new()
    }
}
