//! Native folder picker (`IFileOpenDialog` with `FOS_PICKFOLDERS`).
//!
//! The settings dialog lets the user move the data directory, and a real shell
//! dialog is the only way to get a native "select folder" experience without
//! pulling in an extra plugin.

use windows::Win32::System::Com::{
    CoCreateInstance, CoInitializeEx, CoTaskMemFree, CoUninitialize, CLSCTX_INPROC_SERVER,
    COINIT_APARTMENTTHREADED,
};
use windows::Win32::UI::Shell::{
    FileOpenDialog, IFileOpenDialog, FOS_FORCEFILESYSTEM, FOS_PICKFOLDERS, SIGDN_FILESYSPATH,
};

/// Shows the folder picker; `None` means the user cancelled or COM failed.
pub fn pick_folder() -> Option<String> {
    unsafe {
        // 返回 RPC_E_CHANGED_MODE 说明已有 COM 初始化，可以继续用同一个对话框。
        let initialized = CoInitializeEx(None, COINIT_APARTMENTTHREADED).is_ok();
        let picked = pick_folder_inner();
        if initialized {
            CoUninitialize();
        }
        picked
    }
}

unsafe fn pick_folder_inner() -> Option<String> {
    let dialog: IFileOpenDialog =
        CoCreateInstance(&FileOpenDialog, None, CLSCTX_INPROC_SERVER).ok()?;
    let options = dialog.GetOptions().ok()? | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM;
    dialog.SetOptions(options).ok()?;
    // 没有 owner 时对话框也能正常弹出，只是不跟随主窗口模态。
    dialog.Show(None).ok()?;

    let item = dialog.GetResult().ok()?;
    let name = item.GetDisplayName(SIGDN_FILESYSPATH).ok()?;
    let path = name.to_string().ok();
    CoTaskMemFree(Some(name.0 as *const core::ffi::c_void));
    path
}
