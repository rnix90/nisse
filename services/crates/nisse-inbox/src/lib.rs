// SPDX-License-Identifier: GPL-2.0-or-later
//! The items behind the AI Native shell's Actions column (N-940): what New Messages and To-Do show, and where they are kept.
//! No D-Bus and no UI here; the daemon feeds it and the shell reads it (docs/superpowers/plans/2026-12-23-ai-native-shell.md).
mod item;
mod store;
pub mod change;
pub mod notify;
pub mod schedule;
pub mod setup;
pub mod sync;
pub mod twin;
pub mod watchlist;

pub use item::{day_of, item_id, Item, Kind, State};
pub use store::{Store, StoreError};
