// SPDX-License-Identifier: GPL-2.0-or-later
//! Eyes and hands for an agent (ledger N-621): pictures of whatever screen is showing, a virtual mouse and keyboard,
//! and the rules about who may use them.

pub mod cli;
pub mod eye;
pub mod eyes;
pub mod frame;
pub mod handler;
pub mod hands;
pub mod keymap;
pub mod kms;
pub mod atspi;
pub mod mcp;
pub mod person;
pub mod policy;
pub mod proto;
pub mod server;
