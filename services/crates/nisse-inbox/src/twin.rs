// SPDX-License-Identifier: GPL-2.0-or-later
//! One message seen by the computer's app and by the tablet's (N-940e): two items, because each device names its own app, and one row for the person. The rule is the
//! launcher's (nisse-android, `Duplicates.kt`): change it there and here together. Every item stays itself in the store and in sync.
use crate::item::{Item, Kind};

const WINDOW_MS: u64 = 86_400_000;
/// Inside ten minutes it is the same notification reaching a second device.
pub const CLOSE_MS: u64 = 600_000;
/// A line that is the start of the other is the same line cut off only when it is this long.
const MIN_PREFIX: usize = 24;

fn words(text: &str) -> String {
    text.to_lowercase().chars().filter(|c| c.is_alphanumeric()).collect()
}

fn name_parts(name: &str) -> Vec<String> {
    name.to_lowercase().split(|c: char| !c.is_alphanumeric()).filter(|p| !p.is_empty()).map(String::from).collect()
}

fn same_sender(a: &Item, b: &Item) -> bool {
    if words(&a.sender) == words(&b.sender) {
        return true;
    }
    if a.at_ms.abs_diff(b.at_ms) > CLOSE_MS {
        return false;
    }
    let (x, y) = (name_parts(&a.sender), name_parts(&b.sender));
    let (short, long) = if x.len() <= y.len() { (x, y) } else { (y, x) };
    !short.is_empty() && long.starts_with(&short)
}

/// The line without a leading "Sam: " that says the sender again.
fn line<'a>(item: &'a Item, other: &Item) -> &'a str {
    let Some((head, rest)) = item.summary.split_once(": ") else { return &item.summary };
    let head = name_parts(head);
    let says_it = |sender: &str| {
        let name = name_parts(sender);
        !head.is_empty() && (head == name || name.first().is_some_and(|first| head.len() == 1 && head[0] == *first))
    };
    if says_it(&item.sender) || says_it(&other.sender) { rest } else { &item.summary }
}

/// Whether two items are one message, one copy from the computer (no `label`) and one from a phone or tablet.
pub fn twins(a: &Item, b: &Item) -> bool {
    if a.label.is_some() == b.label.is_some() || a.kind != Kind::Message || b.kind != Kind::Message || a.at_ms.abs_diff(b.at_ms) > WINDOW_MS || !same_sender(a, b) {
        return false;
    }
    let (x, y) = (words(line(a, b)), words(line(b, a)));
    if x.is_empty() || y.is_empty() {
        return a.summary == b.summary;
    }
    let (short, long) = if x.len() <= y.len() { (&x, &y) } else { (&y, &x) };
    short == long || (short.chars().count() >= MIN_PREFIX && long.starts_with(short.as_str()))
}
