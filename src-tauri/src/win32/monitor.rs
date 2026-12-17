//! Clipboard change notifications through a message-only window.
//!
//! `AddClipboardFormatListener` requires a real window with a message loop, so
//! this module owns a dedicated thread that lives for the whole process.

use std::sync::Mutex;

use windows::core::{w, PCWSTR};
use windows::Win32::Foundation::{HINSTANCE, HWND, LPARAM, LRESULT, WPARAM};
use windows::Win32::System::DataExchange::AddClipboardFormatListener;
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::UI::WindowsAndMessaging::{
    CreateWindowExW, DefWindowProcW, DispatchMessageW, GetMessageW, RegisterClassW,
    TranslateMessage, HMENU, HWND_MESSAGE, MSG, WINDOW_EX_STYLE, WINDOW_STYLE, WM_CLIPBOARDUPDATE,
    WNDCLASSW,
};

type Handler = Box<dyn Fn() + Send + Sync>;

static HANDLER: Mutex<Option<Handler>> = Mutex::new(None);

unsafe extern "system" fn window_proc(
    hwnd: HWND,
    message: u32,
    wparam: WPARAM,
    lparam: LPARAM,
) -> LRESULT {
    if message == WM_CLIPBOARDUPDATE {
        if let Ok(guard) = HANDLER.lock() {
            if let Some(handler) = guard.as_ref() {
                handler();
            }
        }
        return LRESULT(0);
    }
    DefWindowProcW(hwnd, message, wparam, lparam)
}

/// Starts the clipboard monitor thread. `handler` runs on that thread for every
/// clipboard update, so it must not block for long.
pub fn spawn(handler: impl Fn() + Send + Sync + 'static) -> bool {
    {
        let mut slot = match HANDLER.lock() {
            Ok(slot) => slot,
            Err(poisoned) => poisoned.into_inner(),
        };
        if slot.is_some() {
            return false;
        }
        *slot = Some(Box::new(handler));
    }

    std::thread::Builder::new()
        .name("rditto-clipboard-monitor".to_string())
        .spawn(|| unsafe {
            let class_name = w!("RDittoClipboardMonitor");
            let Ok(module) = GetModuleHandleW(PCWSTR::null()) else {
                return;
            };
            let instance = HINSTANCE(module.0);

            let window_class = WNDCLASSW {
                lpfnWndProc: Some(window_proc),
                hInstance: instance,
                lpszClassName: class_name,
                ..Default::default()
            };
            RegisterClassW(&window_class);

            let hwnd = match CreateWindowExW(
                WINDOW_EX_STYLE(0),
                class_name,
                w!("RDitto clipboard monitor"),
                WINDOW_STYLE(0),
                0,
                0,
                0,
                0,
                HWND_MESSAGE,
                HMENU(std::ptr::null_mut()),
                instance,
                None,
            ) {
                Ok(hwnd) => hwnd,
                Err(_) => return,
            };

            if AddClipboardFormatListener(hwnd).is_err() {
                return;
            }

            let mut message = MSG::default();
            while GetMessageW(&mut message, HWND(std::ptr::null_mut()), 0, 0).as_bool() {
                let _ = TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        })
        .is_ok()
}
