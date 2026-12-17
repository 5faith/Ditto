//! Windows clipboard access through the Win32 clipboard API.
//!
//! Every registered clipboard format is kept as a raw byte payload so that a
//! clip can be written back byte for byte, exactly like the C++ implementation.

use rditto_core::clip_format::{
    FormatMap, FORMAT_DIB, FORMAT_HDROP, FORMAT_TEXT, FORMAT_UNICODE_TEXT,
};
use windows::core::PCWSTR;
use windows::Win32::Foundation::{GlobalFree, HANDLE, HGLOBAL, HWND};
use windows::Win32::System::DataExchange::{
    CloseClipboard, EmptyClipboard, EnumClipboardFormats, GetClipboardData,
    GetClipboardFormatNameW, OpenClipboard, RegisterClipboardFormatW, SetClipboardData,
};
use windows::Win32::System::Memory::{
    GlobalAlloc, GlobalLock, GlobalSize, GlobalUnlock, GMEM_MOVEABLE,
};

const CF_TEXT_ID: u32 = 1;
const CF_BITMAP: u32 = 2;
const CF_METAFILEPICT: u32 = 3;
const CF_DIB_ID: u32 = 8;
const CF_PALETTE: u32 = 9;
const CF_UNICODETEXT_ID: u32 = 13;
const CF_ENHMETAFILE: u32 = 14;
const CF_HDROP_ID: u32 = 15;
const CF_DIBV5_NAME: &str = "CF_DIBV5";
const CF_DIBV5_ID: u32 = 17;
const CF_OWNERDISPLAY: u32 = 0x0080;

/// Formats whose payload is a GDI handle that cannot be stored as bytes.
fn is_handle_format(format: u32) -> bool {
    matches!(
        format,
        CF_BITMAP | CF_METAFILEPICT | CF_PALETTE | CF_ENHMETAFILE | CF_OWNERDISPLAY
    ) || (0x0200..=0x02FF).contains(&format)
}

fn standard_name(format: u32) -> Option<&'static str> {
    match format {
        CF_TEXT_ID => Some(FORMAT_TEXT),
        CF_DIB_ID => Some(FORMAT_DIB),
        CF_UNICODETEXT_ID => Some(FORMAT_UNICODE_TEXT),
        CF_HDROP_ID => Some(FORMAT_HDROP),
        CF_DIBV5_ID => Some(CF_DIBV5_NAME),
        _ => None,
    }
}

fn format_name(format: u32) -> Option<String> {
    if let Some(name) = standard_name(format) {
        return Some(name.to_string());
    }
    let mut buffer = [0u16; 256];
    let length = unsafe { GetClipboardFormatNameW(format, &mut buffer) };
    if length <= 0 {
        return None;
    }
    Some(String::from_utf16_lossy(&buffer[..length as usize]))
}

fn format_id(name: &str) -> Option<u32> {
    match name {
        FORMAT_TEXT => Some(CF_TEXT_ID),
        FORMAT_DIB => Some(CF_DIB_ID),
        FORMAT_UNICODE_TEXT => Some(CF_UNICODETEXT_ID),
        FORMAT_HDROP => Some(CF_HDROP_ID),
        CF_DIBV5_NAME => Some(CF_DIBV5_ID),
        other => {
            let wide: Vec<u16> = other.encode_utf16().chain(std::iter::once(0)).collect();
            let id = unsafe { RegisterClipboardFormatW(PCWSTR(wide.as_ptr())) };
            (id != 0).then_some(id)
        }
    }
}

unsafe fn read_format(format: u32) -> Option<Vec<u8>> {
    let handle = GetClipboardData(format).ok()?;
    if handle.is_invalid() {
        return None;
    }
    let hglobal = HGLOBAL(handle.0);
    let pointer = GlobalLock(hglobal) as *const u8;
    if pointer.is_null() {
        return None;
    }
    let size = GlobalSize(hglobal);
    let data = std::slice::from_raw_parts(pointer, size).to_vec();
    let _ = GlobalUnlock(hglobal);
    Some(data)
}

unsafe fn write_format(format: u32, data: &[u8]) -> bool {
    let Ok(hglobal) = GlobalAlloc(GMEM_MOVEABLE, data.len()) else {
        return false;
    };
    let pointer = GlobalLock(hglobal) as *mut u8;
    if pointer.is_null() {
        let _ = GlobalFree(hglobal);
        return false;
    }
    std::ptr::copy_nonoverlapping(data.as_ptr(), pointer, data.len());
    let _ = GlobalUnlock(hglobal);
    if SetClipboardData(format, HANDLE(hglobal.0)).is_err() {
        let _ = GlobalFree(hglobal);
        return false;
    }
    true
}

/// Reads every storable format currently on the clipboard.
pub fn read_clipboard() -> FormatMap {
    let mut formats = FormatMap::new();
    unsafe {
        if OpenClipboard(HWND(std::ptr::null_mut())).is_err() {
            return formats;
        }
        let mut current = 0u32;
        loop {
            current = EnumClipboardFormats(current);
            if current == 0 {
                break;
            }
            if is_handle_format(current) {
                continue;
            }
            let Some(name) = format_name(current) else {
                continue;
            };
            if let Some(data) = read_format(current) {
                formats.insert(name, data);
            }
        }
        let _ = CloseClipboard();
    }
    formats
}

/// Replaces the clipboard content with `formats`.
pub fn write_clipboard(formats: &FormatMap) -> bool {
    if formats.is_empty() {
        return false;
    }
    unsafe {
        if OpenClipboard(HWND(std::ptr::null_mut())).is_err() {
            return false;
        }
        let mut written = false;
        if EmptyClipboard().is_ok() {
            for (name, data) in formats {
                if data.is_empty() {
                    continue;
                }
                if let Some(id) = format_id(name) {
                    written |= write_format(id, data);
                }
            }
        }
        let _ = CloseClipboard();
        written
    }
}
