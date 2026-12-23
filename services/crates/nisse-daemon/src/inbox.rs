// SPDX-License-Identifier: GPL-2.0-or-later
//! The inbox behind the AI Native shell's New Messages (N-940): watches the session bus for desktop notifications and turns them into items. It is a bus monitor (the
//! bus's own way to watch without taking part), so it reads every `Notify` call and its reply and answers nothing.
use std::collections::HashMap;
use std::sync::{Arc, Mutex};
use std::time::{SystemTime, UNIX_EPOCH};

use futures_util::StreamExt;
use nisse_inbox::notify::{Notification, Tracker};
use nisse_inbox::Store;
use zbus::message::{Message, Type};
use zbus::zvariant::OwnedValue;

const NOTIFICATIONS: &str = "org.freedesktop.Notifications";

/// A `Notify` call: who made it (their unique bus name), its serial and what it says.
pub fn parse_notify(msg: &Message) -> Option<(String, u32, Notification)> {
    let h = msg.header();
    if h.message_type() != Type::MethodCall || h.interface()?.as_str() != NOTIFICATIONS || h.member()?.as_str() != "Notify" {
        return None;
    }
    let sender = h.sender()?.to_string();
    let serial = h.primary().serial_num().get();
    let (app, replaces_id, _icon, summary, body, _actions, _hints, _timeout): (String, u32, String, String, String, Vec<String>, HashMap<String, OwnedValue>, i32) =
        msg.body().deserialize().ok()?;
    Some((sender, serial, Notification { app, replaces_id, summary, body }))
}

/// A method return that could be the answer to a `Notify`: who it is for, which call it answers, and the number it carries.
pub fn parse_reply(msg: &Message) -> Option<(String, u32, u32)> {
    let h = msg.header();
    if h.message_type() != Type::MethodReturn {
        return None;
    }
    let to = h.destination()?.to_string();
    let serial = h.reply_serial()?.get();
    let id: u32 = msg.body().deserialize().ok()?;
    Some((to, serial, id))
}

fn now_ms() -> u64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_millis() as u64).unwrap_or(0)
}

/// A yes/no looked up by a function, remembered for `ttl` (the person's AI Native preference is a file read: not on every bus message).
pub struct CachedFlag {
    ttl: std::time::Duration,
    look: Box<dyn Fn() -> bool + Send + Sync>,
    last: Mutex<Option<(std::time::Instant, bool)>>,
}

impl CachedFlag {
    pub fn new(ttl: std::time::Duration, look: impl Fn() -> bool + Send + Sync + 'static) -> CachedFlag {
        CachedFlag { ttl, look: Box::new(look), last: Mutex::new(None) }
    }

    pub fn get(&self) -> bool {
        let Ok(mut last) = self.last.lock() else { return false };
        match *last {
            Some((at, value)) if at.elapsed() < self.ttl => value,
            _ => {
                let value = (self.look)();
                *last = Some((std::time::Instant::now(), value));
                value
            }
        }
    }
}

/// Becomes a monitor on the session bus and keeps the store up to date until the bus goes away. Notifications are stored only while `enabled` says yes (the person has AI
/// Native on): nothing is kept of a computer that does not use it. `changed` gets a message whenever an item was added.
pub async fn run_monitor(store: Arc<Mutex<Store>>, enabled: Arc<CachedFlag>, changed: tokio::sync::mpsc::UnboundedSender<()>) -> zbus::Result<()> {
    let conn = zbus::connection::Builder::session()?.build().await?;
    let rules = vec![format!("type='method_call',interface='{NOTIFICATIONS}',member='Notify'"), "type='method_return'".to_string()];
    conn.call_method(Some("org.freedesktop.DBus"), "/org/freedesktop/DBus", Some("org.freedesktop.DBus.Monitoring"), "BecomeMonitor", &(rules, 0u32)).await?;
    let mut stream = zbus::MessageStream::from(&conn);
    let mut tracker = Tracker::default();
    while let Some(next) = stream.next().await {
        let Ok(msg) = next else { continue };
        if let Some((sender, serial, n)) = parse_notify(&msg) {
            if enabled.get() {
                tracker.call(&sender, serial, n);
            }
        } else if let Some((to, serial, id)) = parse_reply(&msg) {
            let added = match store.lock() {
                Ok(mut s) => tracker.reply(&to, serial, id, &mut s, now_ms()).is_some(),
                Err(_) => false,
            };
            if added {
                let _ = changed.send(());
            }
        }
    }
    Ok(())
}

/// Where the items are kept: the person's own data folder.
pub fn default_inbox_dir() -> std::path::PathBuf {
    let base = std::env::var_os("XDG_DATA_HOME")
        .filter(|v| !v.is_empty())
        .map(std::path::PathBuf::from)
        .or_else(|| std::env::var_os("HOME").filter(|v| !v.is_empty()).map(|h| std::path::PathBuf::from(h).join(".local/share")))
        .unwrap_or_else(|| std::path::PathBuf::from(".local/share"));
    base.join("nisse/inbox")
}

/// Where the AI Native shell's changeable sections live (the widgets the person has added or changed): the person's own data folder.
pub fn default_sections_dir() -> std::path::PathBuf {
    default_inbox_dir().with_file_name("shell/sections")
}
