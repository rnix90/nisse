// SPDX-License-Identifier: GPL-2.0-or-later
//! A confirmation the AI cannot give (N-812a). The AI runs under the person's own account, so the daemon's check of who is
//! calling (the cgroup) is a net and not a wall: a process can leave its cgroup. The methods only the person may use (approving
//! what the AI asked for, releasing the kill switch, the settings, pairing, undo, the secrets, the setup) therefore also ask
//! polkit, which has the desktop's password box ask the person. The authorization is kept for a few minutes for the process
//! that asked and for no other, so the panel is asked about once in a while and a process the AI started is asked every time,
//! with a box the person sees and the AI cannot answer (the screen tools refuse to type a password into it).
//!
//! Spike 2026-12-10 (tools/vm/polkit_spike.py): a user-service process is challenged, the KDE agent shows the box, the typed
//! password authorizes, the same process is answered at once the next time and another process is challenged again.

use std::collections::HashMap;
use std::time::Duration;

use zbus::zvariant::Value;

/// The polkit action (packaging/rpm/nisse-daemon/org.nisse.confirm.policy).
pub const ACTION: &str = "org.nisse.confirm";

/// How long the box may stay up before the call is refused: time to read it and type a password. The panel waits longer for
/// these calls (DaemonClient::kConfirmWaitMs).
pub const WAIT: Duration = Duration::from_secs(90);

/// The methods that are confirmed. The box shows the action's one fixed line: polkit lets only root or the action's owner pass
/// details, so it cannot name the method; the person has just asked for it in the panel.
pub const METHODS: &[&str] = &[
    "Approve",
    "ReleaseKillSwitch",
    "SetConfig",
    "SetRemoteAccess",
    // opening the port that paired devices use (N-940d)
    "SetSync",
    "StartPairing",
    "CompletePairing",
    "RevokeDevice",
    "Undo",
    "AnswerSecret",
    "RemoveSecret",
    "RunSetup",
    // the password box alone, before the panel puts a secret in the wallet (N-812d)
    "Confirm",
];

/// root's marker: where it exists the confirmation is not asked (the machines the harness installs, which have no one to type a
/// password).
pub const OFF_MARKER: &str = "/etc/nisse/confirm-off";

/// Whether the confirmation is off. The AI runs under the person's account and can set the daemon's environment, so a release
/// daemon obeys only root's marker file; the environment (`NISSE_CONFIRM=off`) counts in a debug build alone, the tests'.
pub fn off(marker: bool, env: Option<&str>, debug: bool) -> bool {
    marker || (debug && env == Some("off"))
}

/// [`off`] for this process.
pub fn is_off() -> bool {
    let env = std::env::var("NISSE_CONFIRM").ok();
    off(std::path::Path::new(OFF_MARKER).exists(), env.as_deref(), cfg!(debug_assertions))
}

/// No confirmed method while the AI uses the screen (N-812d): the password is kept a few minutes for the panel's process, so
/// a click on the panel's own controls then could be the AI's screen tools. The person tries again a few seconds later.
pub fn screen_free(screen_busy: bool) -> Result<(), String> {
    if screen_busy {
        Err("The AI is using the screen, so nothing was done. Try again in a few seconds.".to_string())
    } else {
        Ok(())
    }
}

/// The start time of a process, field 22 of `/proc/PID/stat`. polkit names a process by its pid and start time, so a pid that
/// is reused is not taken for the process that was confirmed. Fields count from the last `)` because the command name may hold
/// spaces and brackets.
pub fn start_time(stat: &str) -> Option<u64> {
    stat.rsplit_once(')')?.1.split_whitespace().nth(19)?.parse().ok()
}

/// One ask of polkit: may this process do this, the person being asked if need be.
#[derive(Debug, Clone, PartialEq)]
pub struct Request {
    pub subject_kind: &'static str,
    pub pid: u32,
    pub start_time: u64,
    pub action: &'static str,
    /// polkit's AllowUserInteraction.
    pub flags: u32,
}

pub fn request(pid: u32, start_time: u64) -> Request {
    Request {
        subject_kind: "unix-process",
        pid,
        start_time,
        action: ACTION,
        flags: 1,
    }
}

/// polkit's answer as a yes or a no in words. `details` holds polkit's `polkit.dismissed` when the person closed the box.
pub fn verdict(authorized: bool, _challenge: bool, dismissed: &str) -> Result<(), String> {
    if authorized {
        Ok(())
    } else if dismissed.contains("dismissed") {
        Err("The confirmation was cancelled, so nothing was done.".to_string())
    } else {
        Err("Your password was not confirmed, so nothing was done.".to_string())
    }
}

#[zbus::proxy(
    interface = "org.freedesktop.PolicyKit1.Authority",
    default_service = "org.freedesktop.PolicyKit1",
    default_path = "/org/freedesktop/PolicyKit1/Authority"
)]
trait Authority {
    fn check_authorization(
        &self,
        subject: &(&str, HashMap<&str, Value<'_>>),
        action_id: &str,
        details: &HashMap<&str, &str>,
        flags: u32,
        cancellation_id: &str,
    ) -> zbus::Result<(bool, bool, HashMap<String, String>)>;

    fn cancel_check_authorization(&self, cancellation_id: &str) -> zbus::Result<()>;
}

/// The confirmation of the process `pid`: polkit asks the person and says yes or no. Anything that goes wrong (no polkit, no
/// answer in time) is a no, in words.
pub async fn ask(pid: u32) -> Result<(), String> {
    let stat = std::fs::read_to_string(format!("/proc/{pid}/stat")).map_err(|_| "The caller is gone.".to_string())?;
    let started = start_time(&stat).ok_or_else(|| "The caller could not be identified.".to_string())?;
    let req = request(pid, started);
    let bus = zbus::Connection::system()
        .await
        .map_err(|_| "The system's password check is not reachable, so nothing was done.".to_string())?;
    let polkit = AuthorityProxy::new(&bus)
        .await
        .map_err(|_| "The system's password check is not reachable, so nothing was done.".to_string())?;
    let subject = (
        req.subject_kind,
        HashMap::from([
            ("pid", Value::from(req.pid)),
            ("start-time", Value::from(req.start_time)),
        ]),
    );
    // no details: polkit refuses them from a caller that is neither root nor the action's owner (seen 2026-12-10)
    let details = HashMap::new();
    static NEXT: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(0);
    let id = format!("nisse-{}-{}", std::process::id(), NEXT.fetch_add(1, std::sync::atomic::Ordering::Relaxed));
    match tokio::time::timeout(WAIT, polkit.check_authorization(&subject, req.action, &details, req.flags, &id)).await {
        Ok(Ok((authorized, challenge, said))) => {
            verdict(authorized, challenge, said.get("polkit.dismissed").map_or("", String::as_str))
        }
        Ok(Err(e)) => {
            eprintln!("nisse-daemon: polkit CheckAuthorization failed: {e}");
            Err("The system's password check did not answer, so nothing was done.".to_string())
        }
        Err(_) => {
            // closes the box, which is still up
            let _ = polkit.cancel_check_authorization(&id).await;
            Err("The password box was not answered in time, so nothing was done.".to_string())
        }
    }
}
