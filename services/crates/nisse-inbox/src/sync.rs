// SPDX-License-Identifier: GPL-2.0-or-later
//! Items in step with a paired phone or tablet (N-940d). A device asks for what changed after a revision and hands back its own changes; both sides settle a disagreement by
//! the same rule, so the order things arrive in does not matter. No network here: the daemon carries it (docs/sync.md). The Android launcher has the same rule.
use crate::item::Item;
use crate::notify::{clean, cut};
use crate::store::{is_old, Store};
use serde::{Deserialize, Serialize};

pub const MAX_PAGE: usize = 500;
const MAX_NAME: usize = 80;

/// An item as it stands, and the revision of its last change in the book it came from.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Change {
    #[serde(flatten)]
    pub item: Item,
    pub rev: u64,
}

/// One answer to "what changed after N": ask again from `next` while `has_more`. When `book` is not the one the device knows, its N means nothing here and it starts from 0.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Page {
    pub book: String,
    pub items: Vec<Change>,
    pub next: u64,
    pub has_more: bool,
}

/// What became of the changes a device sent.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Applied {
    pub added: u32,
    pub updated: u32,
    pub unchanged: u32,
    pub refused: u32,
}

/// The changes after revision `after`, oldest first. `limit` 0 means 100; at most `MAX_PAGE`.
pub fn changes_since(store: &Store, after: u64, limit: usize) -> Page {
    let limit = if limit == 0 { 100 } else { limit.min(MAX_PAGE) };
    let all = store.changed_after(after);
    let has_more = all.len() > limit;
    let items: Vec<Change> = all.into_iter().take(limit).map(|(rev, item)| Change { item: item.clone(), rev }).collect();
    Page { book: store.book().to_string(), next: items.last().map_or(after, |c| c.rev), items, has_more }
}

/// Which side stands when two devices disagree about one item; None when what is here already does. Any decision beats none; the later one wins; at the same moment the
/// stronger state does (archived, answered, to-do). The later time is kept even when the state is the same, or a third device could end up different.
pub fn resolve(here: &Item, there: &Item) -> Option<Item> {
    let key = |i: &Item| (i.decided(), i.decided_ms, i.state.rank());
    (key(there) > key(here)).then(|| Item { state: there.state, decided_ms: there.decided_ms, at_ms: here.at_ms.max(there.at_ms), ..here.clone() })
}

fn name(text: &str) -> String {
    clean(text).chars().take(MAX_NAME).collect()
}

/// What a device sent, held to what this computer would have written itself; None for what is not an item.
fn checked(item: Item, now_ms: u64) -> Option<Item> {
    let id_ok = item.id.len() == 32 && item.id.bytes().all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f'));
    let summary = cut(&clean(&item.summary));
    if !id_ok || summary.is_empty() {
        return None;
    }
    Some(Item {
        source: name(&item.source),
        sender: name(&item.sender),
        summary,
        label: item.label.map(|l| name(&l)).filter(|l| !l.is_empty()),
        // a device whose clock is ahead must not win every disagreement from now on
        at_ms: item.at_ms.min(now_ms),
        decided_ms: item.decided_ms.min(now_ms),
        ..item
    })
}

/// Takes in changes a paired device made.
pub fn apply(store: &mut Store, items: Vec<Item>, now_ms: u64) -> Applied {
    let mut done = Applied::default();
    for item in items {
        let Some(item) = checked(item, now_ms) else {
            done.refused += 1;
            continue;
        };
        // dealt with more than seven days ago: this computer has forgotten it, and takes it back from nobody
        if is_old(&item, now_ms) {
            done.unchanged += 1;
            continue;
        }
        let (next, count) = match store.get(&item.id) {
            None => (Some(store.like_its_twin(item)), &mut done.added),
            Some(here) => (resolve(here, &item), &mut done.updated),
        };
        match next.map(|i| store.write(i)) {
            None => done.unchanged += 1,
            Some(Ok(())) => *count += 1,
            Some(Err(_)) => done.refused += 1,
        }
    }
    done
}

impl Applied {
    /// Whether there is anything for the shell to redraw.
    pub fn changed(&self) -> bool {
        self.added + self.updated > 0
    }
}
