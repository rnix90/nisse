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

/// One thing that needs the person: a message that arrived, a task they moved to To-Do. Only a sender and one line are kept (the full text stays in the app that showed it).
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Item {
    pub id: String,
    pub source: String,
    pub sender: String,
    pub summary: String,
    pub at_ms: u64,
    pub state: State,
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

/// A stable 128-bit id, 32 hex digits, from what the item is: two devices that saw the same thing at the same time agree on it (the sync of N-940 relies on that).
/// Two FNV-1a passes with different seeds; this is an identifier and not a security measure.
pub fn item_id(source: &str, sender: &str, at_ms: u64, text: &str) -> String {
    let at = at_ms.to_be_bytes();
    let parts: [&[u8]; 4] = [source.as_bytes(), sender.as_bytes(), &at, text.as_bytes()];
    let a = fnv1a(0xcbf2_9ce4_8422_2325, &parts);
    let b = fnv1a(0x8422_2325_cbf2_9ce4, &parts);
    format!("{a:016x}{b:016x}")
}
