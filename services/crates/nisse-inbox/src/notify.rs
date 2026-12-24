// SPDX-License-Identifier: GPL-2.0-or-later
//! Desktop notifications as items (N-940). The daemon watches `org.freedesktop.Notifications.Notify` calls and their replies on the session bus and feeds them here.
use crate::item::{day_of, item_id, Item, Kind, State};
use crate::store::Store;
use std::collections::HashMap;

/// What a `Notify` call carries that matters here.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Notification {
    pub app: String,
    pub replaces_id: u32,
    pub summary: String,
    pub body: String,
}

const MAX_LINE: usize = 160;

fn decode_entities(text: &str) -> String {
    text.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&#39;", "'").replace("&apos;", "'").replace("&nbsp;", " ").replace("&amp;", "&")
}

/// Plain one-line text from a notification string: markup removed (bodies arrive wrapped as `<?xml version="1.0"?><html>...</html>`, and a line-breaking tag is a space),
/// entities decoded, white space collapsed.
pub(crate) fn clean(text: &str) -> String {
    let mut out = String::with_capacity(text.len());
    let mut tag = String::new();
    let mut in_tag = false;
    for c in text.chars() {
        match c {
            '<' => {
                in_tag = true;
                tag.clear();
            }
            '>' if in_tag => {
                in_tag = false;
                // only tags that break a line separate words (a bold run inside a word must not gain a space)
                let name = tag.trim_start_matches('/').split(|c: char| !c.is_ascii_alphanumeric()).next().unwrap_or("").to_ascii_lowercase();
                if matches!(name.as_str(), "br" | "p" | "div" | "li" | "ul" | "ol" | "tr" | "td" | "h1" | "h2" | "h3" | "h4" | "h5" | "h6" | "html" | "body") || tag.starts_with('?') {
                    out.push(' ');
                }
            }
            _ if in_tag => tag.push(c),
            _ => out.push(c),
        }
    }
    decode_entities(&out).split_whitespace().collect::<Vec<_>>().join(" ")
}

pub(crate) fn cut(line: &str) -> String {
    if line.chars().count() <= MAX_LINE {
        return line.to_string();
    }
    let mut cut: String = line.chars().take(MAX_LINE - 3).collect();
    while cut.ends_with(' ') {
        cut.pop();
    }
    cut.push_str("...");
    cut
}

fn is_ours(app: &str) -> bool {
    app.to_ascii_lowercase().starts_with("nisse")
}

/// The item for a notification, or None for our own and for empty ones. The sender is the title (chat apps put the person there), the line is the body; a title alone is the
/// line, sent by the app.
pub fn to_item(n: &Notification, at_ms: u64) -> Option<Item> {
    if is_ours(&n.app) {
        return None;
    }
    let title = clean(&n.summary);
    let body = clean(&n.body);
    let (sender, line) = match (title.is_empty(), body.is_empty()) {
        (true, true) => return None,
        (false, true) => (clean(&n.app), title),
        (true, false) => (clean(&n.app), body),
        (false, false) => (title, body),
    };
    let line = cut(&line);
    let source = clean(&n.app);
    Some(Item { id: item_id(&source, &sender, day_of(at_ms), &line), source, sender, summary: line, at_ms, state: State::New, kind: Kind::Message, decided_ms: 0, label: None })
}

/// Pairs each `Notify` call with its reply (which carries the notification's number) so an app that updates its notification replaces the item instead of adding another.
#[derive(Default)]
pub struct Tracker {
    pending: HashMap<(String, u32), Notification>,
    items: HashMap<u32, String>,
}

impl Tracker {
    /// A `Notify` call: `sender` is the caller's unique bus name and `serial` the serial of the message (serials are per connection, so both are needed).
    pub fn call(&mut self, sender: &str, serial: u32, n: Notification) {
        self.pending.insert((sender.to_string(), serial), n);
        if self.pending.len() > 256 {
            // a reply that never came: keep the table small
            if let Some(oldest) = self.pending.keys().min_by_key(|(_, s)| *s).cloned() {
                self.pending.remove(&oldest);
            }
        }
    }

    /// The reply to the call with `reply_serial` made by `caller` (the reply's destination), carrying the notification's number. Adds the item (archiving the one it
    /// replaces) and returns its id.
    pub fn reply(&mut self, caller: &str, reply_serial: u32, notification_id: u32, store: &mut Store, at_ms: u64) -> Option<String> {
        let n = self.pending.remove(&(caller.to_string(), reply_serial))?;
        let item = to_item(&n, at_ms)?;
        let replaced = if n.replaces_id != 0 { self.items.get(&n.replaces_id).cloned() } else { None };
        let id = item.id.clone();
        if let Some(old) = replaced {
            if old != id {
                store.replaced(&old);
            }
        }
        store.arrived(item);
        self.items.insert(notification_id, id.clone());
        Some(id)
    }
}
