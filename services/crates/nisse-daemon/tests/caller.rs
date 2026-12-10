// SPDX-License-Identifier: GPL-2.0-or-later
//! Review of Milestone 2 (finding 5): the AI's own processes (Claude Code and its tools under the daemon's unit, the quiet jobs
//! under nisse-job-*) are told apart from the person's panel and terminals by their cgroup.
use nisse_daemon::dbus::is_ai_cgroup;

#[test]
fn the_ais_own_processes_are_told_apart_from_the_persons() {
    let base = "0::/user.slice/user-1000.slice/user@1000.service/app.slice/";
    assert!(is_ai_cgroup(&format!("{base}nisse-daemon.service\n")));
    assert!(is_ai_cgroup(&format!("{base}nisse-job-backup-notes.service\n")));
    assert!(!is_ai_cgroup(&format!("{base}app-org.kde.konsole-1234.scope\n")));
    assert!(!is_ai_cgroup("0::/user.slice/user-1000.slice/user@1000.service/session.slice/plasma-plasmashell.service\n"));
    assert!(!is_ai_cgroup(&format!("{base}app-nisse-panel@abc.service\n")));
    assert!(!is_ai_cgroup("0::/user.slice/user-1000.slice/session-3.scope\n"));
    assert!(!is_ai_cgroup(""));
}

// Milestone 2, second review (C1): a caller that cannot be identified is refused, not let through. dbus-send without a
// reply exits before the daemon asks who sent the message, and an unreadable cgroup is not proof of a person.
#[test]
fn a_caller_that_cannot_be_identified_is_refused() {
    use nisse_daemon::dbus::caller_verdict;
    let person = "0::/user.slice/user-1000.slice/user@1000.service/app.slice/app-nisse-panel@abc.service\n";
    let ai = "0::/user.slice/user-1000.slice/user@1000.service/app.slice/nisse-daemon.service\n";
    assert!(caller_verdict(Some(person)).is_ok());
    assert!(caller_verdict(Some(ai)).is_err());
    assert!(caller_verdict(None).is_err());
}
