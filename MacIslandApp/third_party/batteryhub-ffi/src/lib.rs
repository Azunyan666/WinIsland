//! C ABI shim around BatteryHub (third_party/batteryhub) for WinIsland.
//!
//! BatteryHub is a Rust recode of krisgfx9's Wireless-Device-Battery-Monitor (GPL-3.0). This crate
//! exposes its `poll_all_devices()` as a plain C function that returns the same JSON array the
//! upstream `batteryhub-json` binary prints, so the C++ side can load it with LoadLibrary at
//! runtime and fall back gracefully when the DLL is missing.
//!
//! Layout of one array element (upstream format, extra fields are additive):
//! {"key":"…","name":"…","via":"…","kind":"mouse|keyboard|headset|gamepad|phone|other",
//!  "percent":77,"level":"…","detail":"…","charging":false,"full":false,"asleep":false,
//!  "connected":true,"millivolts":0,"graceSec":0}

use std::ffi::c_char;
use std::ffi::CString;

use batteryhub::{DeviceKind, DeviceStatus};

fn escape(s: &str) -> String {
    let mut o = String::with_capacity(s.len() + 8);
    for c in s.chars() {
        match c {
            '"' => o.push_str("\\\""),
            '\\' => o.push_str("\\\\"),
            '\n' => o.push_str("\\n"),
            '\r' => o.push_str("\\r"),
            '\t' => o.push_str("\\t"),
            c if (c as u32) < 0x20 => o.push_str(&format!("\\u{:04x}", c as u32)),
            c => o.push(c),
        }
    }
    o
}

fn kind(k: DeviceKind) -> &'static str {
    match k {
        DeviceKind::Mouse => "mouse",
        DeviceKind::Headset | DeviceKind::Earbuds => "headset",
        DeviceKind::Keyboard => "keyboard",
        DeviceKind::Gamepad => "gamepad",
        DeviceKind::Phone => "phone",
        // Microphone, Speaker and anything added upstream later
        _ => "other",
    }
}

fn to_json(list: &[DeviceStatus]) -> String {
    let items: Vec<String> = list
        .iter()
        .map(|s| {
            let detail = if s.detail.is_empty() {
                s.buds.and_then(|b| b.levels()).unwrap_or_default()
            } else {
                s.detail.clone()
            };
            let (hw_vid, hw_pid) = s.hw.unwrap_or((0, 0));
            format!(
                "{{\"key\":\"{}\",\"name\":\"{}\",\"via\":\"{}\",\"kind\":\"{}\",\"percent\":{},\"level\":\"{}\",\"detail\":\"{}\",\"charging\":{},\"full\":{},\"asleep\":{},\"connected\":{},\"millivolts\":{},\"graceSec\":{},\"vid\":{},\"hwVid\":{},\"hwPid\":{}}}",
                escape(&s.key),
                escape(&s.name),
                escape(&s.via),
                kind(s.kind),
                s.percent,
                escape(&s.level_text),
                escape(&detail),
                s.charging,
                s.full,
                s.asleep,
                s.connected,
                s.millivolts,
                s.grace_sec,
                s.vid,
                hw_vid,
                hw_pid
            )
        })
        .collect();
    format!("[{}]", items.join(","))
}

/// Polls every device once and returns a UTF-8 JSON array.
///
/// The string is allocated by Rust; the caller must release it with
/// `batteryhub_free_string`. Never returns NULL; on an internal panic it returns "[]".
#[unsafe(no_mangle)]
pub extern "C" fn batteryhub_poll_json() -> *mut c_char {
    // English texts ("2.4 GHz receiver", "Low"...) whatever the Windows language.
    batteryhub::i18n::set_language("en");
    let json = std::panic::catch_unwind(|| to_json(&batteryhub::poll_all_devices()))
        .unwrap_or_else(|_| "[]".to_string());
    match CString::new(json) {
        Ok(text) => text.into_raw(),
        Err(_) => CString::new("[]").unwrap().into_raw(),
    }
}

/// Frees a string previously returned by `batteryhub_poll_json`.
///
/// # Safety
/// `text` must be NULL or a pointer returned by `batteryhub_poll_json` that has not been freed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn batteryhub_free_string(text: *mut c_char) {
    if !text.is_null() {
        drop(unsafe { CString::from_raw(text) });
    }
}

/// ABI/API version so the C++ side can refuse an incompatible DLL. Bump on breaking change.
#[unsafe(no_mangle)]
pub extern "C" fn batteryhub_abi_version() -> u32 {
    1
}
