// SPDX-License-Identifier: GPL-2.0-or-later
//! Who may do what (design section 8). Pure: the server finds out who is calling and what is on screen, this says yes
//! or no.

use crate::proto::{ActKind, ErrorKind, Op, WireError};

/// The first uid Fedora gives a person.
const FIRST_PERSON_UID: u32 = 1000;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Caller {
    pub uid: u32,
    /// An administrator (member of `wheel`).
    pub wheel: bool,
    /// Inside a remote login (SSH).
    pub remote: bool,
    /// The peer is nisse's daemon.
    pub daemon: bool,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ScreenKind {
    Person,
    Login,
    Setup,
}

/// What is showing on the computer's screen now.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Screen {
    pub uid: u32,
    pub kind: ScreenKind,
    /// The logind session id.
    pub session: String,
    pub user: String,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct State {
    /// A kill switch is engaged.
    pub stopped: bool,
    pub approval_waiting: bool,
    /// Remote Screen Control is on.
    pub remote_allowed: bool,
}

pub type Refusal = WireError;

fn refuse(kind: ErrorKind, message: &str) -> Result<(), Refusal> {
    Err(WireError::new(kind, message))
}

/// Who may use screen control at all.
fn may_use(caller: &Caller, state: &State) -> Result<(), Refusal> {
    if caller.remote && !state.remote_allowed {
        return refuse(ErrorKind::NotAllowed, "Remote Screen Control is off.");
    }
    if caller.uid != 0 && !caller.wheel {
        return refuse(ErrorKind::NotAllowed, "Screen control needs an administrator account.");
    }
    Ok(())
}

pub fn decide(op: &Op, caller: &Caller, screen: &Screen, state: &State) -> Result<(), Refusal> {
    let root = caller.uid == 0;
    match op {
        Op::Ping => Ok(()),
        // Stopping is always welcome from a person: it is the kill switch.
        Op::Stop { engaged: true } if root || caller.uid >= FIRST_PERSON_UID => Ok(()),
        // The AI runs as the person, so the person's own programs must not be able to undo a stop or an approval.
        Op::Stop { .. } | Op::Approvals { .. } => {
            if root || (caller.daemon && matches!(op, Op::Stop { engaged: false } | Op::Approvals { .. })) {
                Ok(())
            } else {
                refuse(ErrorKind::NotAllowed, "Only nisse itself can do that.")
            }
        }
        // Managing the saved list is not acting on the screen, so a stop or a waiting approval does not hold it.
        Op::PasswordSet { .. } | Op::PasswordList | Op::PasswordRemove { .. } => may_use(caller, state),
        Op::Observe { .. } | Op::Read { .. } | Op::Act(_) => {
            if state.stopped {
                return refuse(ErrorKind::Stopped, "All AI activity is stopped.");
            }
            may_use(caller, state)?;
            if !root && screen.kind == ScreenKind::Person && screen.uid != caller.uid {
                return refuse(ErrorKind::NotAllowed, "Another person's session is on the screen.");
            }
            match op {
                Op::Act(args) if state.approval_waiting && args.kind != ActKind::WaitSettled => {
                    refuse(ErrorKind::ApprovalWaiting, "An approval is waiting for your answer.")
                }
                _ => Ok(()),
            }
        }
    }
}
