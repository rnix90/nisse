// SPDX-License-Identifier: GPL-2.0-or-later
//! A picture of one app's window (N-940f), for a watched app that tells the accessibility bus nothing: some web pages, games and programs with a toolkit of their own. KWin takes
//! it, of that window alone, whether or not another window covers it. KWin gives pictures only to programs whose desktop file asks for them: this daemon's does
//! (`org.nisse.Daemon1.desktop`), so the AI's own processes get nothing new from it.
use std::collections::HashMap;
use std::io::Read;

use nisse_inbox::watchlist::plain_id;
use nisse_screen::frame::Frame;
use zbus::zvariant::{Fd, OwnedValue, Value};

/// Twice an 8K screen, four bytes a pixel.
const MAX_BYTES: u64 = 7680 * 4320 * 2 * 4;

/// Takes the picture of an app's window. The real one asks KWin; tests hand out drawn ones.
pub trait Camera {
    /// None when the app has no window, or only a minimized one.
    fn picture(&self, app_id: &str) -> Option<Frame>;
}

fn number(info: &HashMap<String, OwnedValue>, key: &str) -> Option<u32> {
    match &**info.get(key)? {
        Value::U32(n) => Some(*n),
        Value::I32(n) => u32::try_from(*n).ok(),
        _ => None,
    }
}

fn text<'a>(info: &'a HashMap<String, OwnedValue>, key: &str) -> &'a str {
    match info.get(key).map(|v| &**v) {
        Some(Value::Str(s)) => s.as_str(),
        _ => "",
    }
}

/// KWin's raw rows as a picture. `format` is Qt's number for how a pixel is laid out: 4 to 6 are blue, green, red, then a spare byte, and 16 to 18 red, green, blue, then a spare.
pub fn from_raw(bytes: &[u8], w: u32, h: u32, stride: u32, format: u32) -> Option<Frame> {
    let order = match format {
        4..=6 => [2, 1, 0],
        16..=18 => [0, 1, 2],
        _ => return None,
    };
    let (row, stride) = (w as usize * 4, stride as usize);
    if w == 0 || h == 0 || stride < row || bytes.len() < stride * (h as usize - 1) + row {
        return None;
    }
    let mut rgb = Vec::with_capacity(w as usize * h as usize * 3);
    for line in 0..h as usize {
        for pixel in bytes[line * stride..line * stride + row].as_chunks::<4>().0 {
            rgb.extend(order.map(|i| pixel[i]));
        }
    }
    Some(Frame { w, h, rgb })
}

/// KWin on the session bus.
pub struct KWinCamera {
    bus: zbus::Connection,
    handle: tokio::runtime::Handle,
}

impl KWinCamera {
    /// Call it off the runtime's own threads: it blocks while it connects.
    pub fn new(handle: tokio::runtime::Handle) -> Option<KWinCamera> {
        let bus = handle.block_on(zbus::Connection::session()).ok()?;
        Some(KWinCamera { bus, handle })
    }

    /// The ids of the app's windows that are on the screen. KWin's window search finds them by a word (it looks in their class and title); its own record of each says whose it is.
    async fn windows(&self, app_id: &str) -> Option<Vec<String>> {
        let word = app_id.rsplit('.').next().unwrap_or(app_id);
        let found = self.bus.call_method(Some("org.kde.KWin"), "/WindowsRunner", Some("org.kde.krunner1"), "Match", &(word,)).await.ok()?;
        let found: Vec<(String, String, String, i32, f64, HashMap<String, OwnedValue>)> = found.body().deserialize().ok()?;
        let mut ours = Vec::new();
        for (id, ..) in found {
            // "0_{uuid}": what choosing it would do, and the window
            let Some((_, uuid)) = id.split_once('_') else { continue };
            let Ok(reply) = self.bus.call_method(Some("org.kde.KWin"), "/KWin", Some("org.kde.KWin"), "getWindowInfo", &(uuid,)).await else { continue };
            let Ok(info) = reply.body().deserialize::<HashMap<String, OwnedValue>>() else { continue };
            let minimized = matches!(info.get("minimized").map(|v| &**v), Some(Value::Bool(true)));
            if plain_id(text(&info, "desktopFile")).eq_ignore_ascii_case(app_id) && !minimized {
                ours.push(uuid.to_string());
            }
        }
        ours.dedup();
        Some(ours)
    }

    async fn capture(&self, window: &str) -> Option<Frame> {
        let (mut from, to) = std::io::pipe().ok()?;
        let read = tokio::task::spawn_blocking(move || {
            let mut bytes = Vec::new();
            from.by_ref().take(MAX_BYTES).read_to_end(&mut bytes).ok().map(|_| bytes)
        });
        let options: HashMap<&str, Value<'_>> = HashMap::from([("include-decoration", Value::Bool(false)), ("native-resolution", Value::Bool(true))]);
        let reply = self.bus.call_method(Some("org.kde.KWin"), "/org/kde/KWin/ScreenShot2", Some("org.kde.KWin.ScreenShot2"), "CaptureWindow", &(window, options, Fd::from(&to))).await;
        drop(to); // KWin has its own copy: when it closes that, the picture is whole
        let info: HashMap<String, OwnedValue> = match reply {
            Ok(reply) => reply.body().deserialize().ok()?,
            Err(error) => {
                eprintln!("nisse-daemon: KWin gave no picture of a watched window: {error}");
                return None;
            }
        };
        let bytes = tokio::time::timeout(std::time::Duration::from_secs(10), read).await.ok()?.ok()??;
        from_raw(&bytes, number(&info, "width")?, number(&info, "height")?, number(&info, "stride")?, number(&info, "format")?)
    }
}

impl Camera for KWinCamera {
    fn picture(&self, app_id: &str) -> Option<Frame> {
        self.handle.block_on(async {
            // the largest window is the one worth reading; the others are its dialogs and palettes
            let mut best: Option<Frame> = None;
            for window in self.windows(app_id).await?.iter().take(4) {
                if let Some(frame) = self.capture(window).await {
                    if best.as_ref().is_none_or(|b| u64::from(frame.w) * u64::from(frame.h) > u64::from(b.w) * u64::from(b.h)) {
                        best = Some(frame);
                    }
                }
            }
            best
        })
    }
}
