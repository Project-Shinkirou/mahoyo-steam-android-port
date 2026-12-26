// Keep the media exports in this library so there is a single core library.
extern crate mahoyo_media;
use std::ffi::c_void;

unsafe extern "C" {
    fn mahoyo_native_query(version: u32, api: *mut *const c_void) -> i32;
}

/// # Safety
/// The host must supply a writable API pointer slot or null, per ABI v4.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn shinki_emu_query(version: u32, api: *mut *const c_void) -> i32 {
    unsafe { mahoyo_native_query(version, api) }
}
