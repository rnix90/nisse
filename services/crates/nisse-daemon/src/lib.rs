// SPDX-License-Identifier: GPL-2.0-or-later
//! The nisse daemon: runs Claude Code sessions for the panel and exposes them over D-Bus.

pub mod activity;
pub mod antigravity;
pub mod approvals;
pub mod atspi;
pub mod backend;
pub mod codex;
pub mod confirm;
pub mod dbus;
pub mod devices;
pub mod events;
pub mod grok;
pub mod inbox;
pub mod killswitch;
pub mod provider;
pub mod remote;
pub mod runner;
pub mod screen;
pub mod snapshots;
pub mod state;
pub mod sudo;
pub mod syncport;
pub mod turns;
pub mod undo;
pub mod usage;
pub mod watch;
