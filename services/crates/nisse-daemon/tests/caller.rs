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
