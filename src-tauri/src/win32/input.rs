//! Keystroke injection and foreground window tracking.

use std::sync::atomic::{AtomicIsize, Ordering};

use rditto_platform::WindowInfo;
use windows::core::PWSTR;
use windows::Win32::Foundation::{CloseHandle, HWND};
use windows::Win32::System::Threading::{
    OpenProcess, QueryFullProcessImageNameW, PROCESS_NAME_WIN32, PROCESS_QUERY_LIMITED_INFORMATION,
};
use windows::Win32::UI::Input::KeyboardAndMouse::{
    SendInput, INPUT, INPUT_0, INPUT_KEYBOARD, KEYBDINPUT, KEYBD_EVENT_FLAGS, KEYEVENTF_KEYUP,
    VIRTUAL_KEY, VK_CONTROL, VK_V,
};
use windows::Win32::UI::WindowsAndMessaging::{
    GetForegroundWindow, GetWindowTextW, GetWindowThreadProcessId, SetForegroundWindow,
};

static LAST_FOREGROUND: AtomicIsize = AtomicIsize::new(0);

/// Remembers the window that had focus before RDitto stole it.
pub fn remember_foreground() {
    unsafe {
        let hwnd = GetForegroundWindow();
        LAST_FOREGROUND.store(hwnd.0 as isize, Ordering::SeqCst);
    }
}

/// Restores the remembered window, returning whether it could be focused.
pub fn restore_foreground() -> bool {
    let raw = LAST_FOREGROUND.load(Ordering::SeqCst);
    if raw == 0 {
        return false;
    }
    let hwnd = HWND(raw as *mut core::ffi::c_void);
    unsafe { SetForegroundWindow(hwnd).as_bool() }
}

fn process_name(pid: u32) -> String {
    unsafe {
        let Ok(handle) = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid) else {
            return String::new();
        };
        let mut buffer = [0u16; 1024];
        let mut size = buffer.len() as u32;
        let result = QueryFullProcessImageNameW(
            handle,
            PROCESS_NAME_WIN32,
            PWSTR(buffer.as_mut_ptr()),
            &mut size,
        );
        let _ = CloseHandle(handle);
        if result.is_err() {
            return String::new();
        }
        let path = String::from_utf16_lossy(&buffer[..size as usize]);
        path.rsplit(['\\', '/']).next().unwrap_or("").to_string()
    }
}

pub fn foreground_window() -> WindowInfo {
    unsafe {
        let hwnd = GetForegroundWindow();
        if hwnd.0.is_null() {
            return WindowInfo::default();
        }
        let mut title = [0u16; 512];
        let length = GetWindowTextW(hwnd, &mut title).max(0) as usize;
        let mut pid = 0u32;
        GetWindowThreadProcessId(hwnd, Some(&mut pid));
        WindowInfo {
            handle: hwnd.0 as usize as u64,
            pid: pid as u64,
            title: String::from_utf16_lossy(&title[..length.min(512)]),
            app_name: process_name(pid),
        }
    }
}

fn key_event(key: VIRTUAL_KEY, flags: KEYBD_EVENT_FLAGS) -> INPUT {
    INPUT {
        r#type: INPUT_KEYBOARD,
        Anonymous: INPUT_0 {
            ki: KEYBDINPUT {
                wVk: key,
                wScan: 0,
                dwFlags: flags,
                time: 0,
                dwExtraInfo: 0,
            },
        },
    }
}

/// Sends Ctrl+V to the foreground window.
pub fn send_paste() -> bool {
    let inputs = [
        key_event(VK_CONTROL, KEYBD_EVENT_FLAGS(0)),
        key_event(VK_V, KEYBD_EVENT_FLAGS(0)),
        key_event(VK_V, KEYEVENTF_KEYUP),
        key_event(VK_CONTROL, KEYEVENTF_KEYUP),
    ];
    let sent = unsafe { SendInput(&inputs, std::mem::size_of::<INPUT>() as i32) };
    sent == inputs.len() as u32
}
