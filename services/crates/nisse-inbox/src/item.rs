// SPDX-License-Identifier: GPL-2.0-or-later
use serde::{Deserialize, Serialize};

/// Where an item stands for the person.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum State {
    New,
    Todo,
    Archived,
    Answered,
}

impl State {
    /// Which state stands when two devices decided at the same moment: the stronger one.
    pub(crate) fn rank(self) -> u8 {
        match self {
            State::New => 0,
            State::Todo => 1,
            State::Answered => 2,
            State::Archived => 3,
        }
    }
}

/// A message that arrived, or a task the person wrote themselves (the launcher has a box for that).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum Kind {
    #[default]
    Message,
    Task,
}

/// One thing that needs the person: a message that arrived, a task they moved to To-Do. Only a sender and one line are kept (the full text stays in the app that showed it).
/// This is version 1 of the format a paired phone shares (N-940d); the fields after `state` are absent in older lines and read as their defaults.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Item {
    pub id: String,
    /// What the device that saw it calls the app: the name in the notification on a computer, the package name on Android.
    pub source: String,
    pub sender: String,
    pub summary: String,
    pub at_ms: u64,
    pub state: State,
    #[serde(default)]
    pub kind: Kind,
    /// When the person last decided something about it (moved, archived, answered, undid); 0 while they have decided nothing.
    #[serde(default)]
    pub decided_ms: u64,
    /// The app's name for people, when `source` is not one (a phone sends it).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub label: Option<String>,
}

impl Item {
    /// Whether anything but "it just arrived" has happened to it.
    pub fn decided(&self) -> bool {
        self.state != State::New || self.decided_ms > 0
    }
}

const DAY_MS: u64 = 86_400_000;

/// The UTC day number of a time in Unix milliseconds: the stamp in a message's id.
pub fn day_of(at_ms: u64) -> u64 {
    at_ms / DAY_MS
}

fn fnv1a(seed: u64, parts: &[&[u8]]) -> u64 {
    let mut h = seed;
    for part in parts {
        for b in *part {
            h ^= u64::from(*b);
            h = h.wrapping_mul(0x0000_0100_0000_01b3);
        }
        h ^= 0xff; // a separator, so ("ab", "c") and ("a", "bc") differ
        h = h.wrapping_mul(0x0000_0100_0000_01b3);
    }
    h
}

/// A stable 128-bit id, 32 hex digits, from what the item is: two devices that saw the same thing on the same day agree on it (N-940d relies on that, and the launcher has the
/// same function: never change it). `stamp` is the UTC day (`day_of`) for a message, and the exact milliseconds for a task the person writes.
/// Two FNV-1a passes with different seeds; this is an identifier and not a security measure.
pub fn item_id(source: &str, sender: &str, stamp: u64, text: &str) -> String {
    let at = stamp.to_be_bytes();
    let parts: [&[u8]; 4] = [source.as_bytes(), sender.as_bytes(), &at, text.as_bytes()];
    let a = fnv1a(0xcbf2_9ce4_8422_2325, &parts);
    let b = fnv1a(0x8422_2325_cbf2_9ce4, &parts);
    format!("{a:016x}{b:016x}")
}
