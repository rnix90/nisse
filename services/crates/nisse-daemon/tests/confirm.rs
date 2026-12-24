// SPDX-License-Identifier: GPL-2.0-or-later
//! N-812a: the person-only methods also need a confirmation the AI cannot give: polkit asks the person for their password
//! (kept a few minutes for that process alone). The pure parts are here; the real ask is checked on a VM
//! (tools/vm/polkit_confirm_check.py).
use nisse_daemon::confirm::{request, start_time, verdict, ACTION, METHODS};

#[test]
fn a_process_is_named_by_its_start_time_too() {
    // field 22 of /proc/PID/stat, counted from the last ')' because the command name may hold spaces and brackets
    let stat = "4242 (nisse (panel) x) S 1 4242 4242 0 -1 4194560 100 0 0 0 5 3 0 0 20 0 4 0 987654 1000000 500 \
                18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 2 0 0 0 0 0";
    assert_eq!(start_time(stat), Some(987654));
    assert_eq!(start_time("no brackets here"), None);
    assert_eq!(start_time("1 (x) S 1 2"), None, "too short");
}

#[test]
fn the_ask_names_the_process_and_the_action() {
    let ask = request(4242, 987654);
    assert_eq!(ask.subject_kind, "unix-process");
    assert_eq!(ask.pid, 4242);
    assert_eq!(ask.start_time, 987654);
    assert_eq!(ask.action, ACTION);
    assert_eq!(ACTION, "org.nisse.confirm");
    assert_eq!(ask.flags, 1, "the person may be asked: AllowUserInteraction");
}

#[test]
fn only_an_authorized_answer_is_a_yes() {
    assert!(verdict(true, false, "").is_ok());
    let no = verdict(false, true, "").unwrap_err();
    assert!(no.contains("password"), "{no}");
    let dismissed = verdict(false, false, "polkit.dismissed").unwrap_err();
    assert!(dismissed.contains("cancel"), "{dismissed}");
    // a challenge that was not met and a plain refusal are both a no
    assert!(verdict(false, false, "").is_err());
}

#[test]
fn every_person_only_method_is_confirmed() {
    for needed in ["Approve", "ReleaseKillSwitch", "SetConfig", "SetRemoteAccess", "StartPairing", "CompletePairing",
                   "RevokeDevice", "Undo", "AnswerSecret", "RemoveSecret", "RunSetup", "Confirm"] {
        assert!(METHODS.contains(&needed), "{needed} is not confirmed");
    }
}

// Built, tested and never called is the recurring bug: every method in the list asks, and no person-only method is left that
// checks the cgroup alone.
#[test]
fn every_confirmed_method_really_asks() {
    let source = include_str!("../src/dbus.rs");
    for method in METHODS {
        let call = format!("person_confirmed(conn, &header, \"{method}\", screen_busy(&self.core))");
        assert!(source.contains(&call), "{method} does not ask for the confirmation");
    }
    // The AI Native shell's own buttons (N-940) are person-only by the cgroup check and ask for no password: Change This (ask, Keep? Yes or No, undo one step) and the
    // one-time answer about a cloud AI reading a watched app. A polkit prompt on each press would make them unusable; the AI cannot call them (a session in an AI cgroup is refused)
    // and what they can do is bounded (a staged copy of one section folder, an answer, a flag). Any other method that checks the cgroup alone is a failure of this test.
    const SHELL_BUTTONS: [&str; 4] = ["change_section", "keep_change", "undo_change", "set_cloud_watching"];
    let mut start = 0;
    while let Some(at) = source[start..].find("person_only(conn, &header)") {
        let at = start + at;
        let name = source[..at].rfind("async fn ").map(|i| source[i + 9..].split('(').next().unwrap_or("").trim().to_string()).unwrap_or_default();
        assert!(SHELL_BUTTONS.contains(&name.as_str()), "{name} checks the cgroup and does not ask for the confirmation");
        start = at + 1;
    }
}

// What turns the confirmation off must not be something the AI can set: it runs under the person's account and can change
// the daemon's environment, so a release daemon obeys only a file in /etc (root's), and the environment only in a debug build,
// which is the tests' and never the image's.
#[test]
fn only_root_can_turn_the_confirmation_off_in_a_release_daemon() {
    use nisse_daemon::confirm::off;
    assert!(off(true, None, false), "the marker file, in any build");
    assert!(!off(false, Some("off"), false), "the environment, in a release build, is the AI's to set: ignored");
    assert!(off(false, Some("off"), true), "a debug build (the tests) obeys the environment");
    assert!(!off(false, Some("on"), true));
    assert!(!off(false, None, true));
    assert!(!off(false, None, false));
}

// Run by hand on a machine with polkit (cargo test -- --ignored real_): the real call, which outside a desktop session is a
// plain no, never an error of the call itself.
#[tokio::test]
#[ignore]
async fn real_polkit_answers_the_call() {
    let said = nisse_daemon::confirm::ask(std::process::id()).await;
    eprintln!("{said:?}");
    assert!(!format!("{said:?}").contains("did not answer"), "{said:?}");
}

// The panel waits while the person types the password: its ordinary calls give up after 5 seconds, so every confirmed method
// it calls goes through its long-waiting interface (DaemonClient::confirmed), and that wait is longer than the daemon's own.
#[test]
fn the_panel_waits_for_the_person_on_every_confirmed_method() {
    let panel = include_str!("../../../../panel/src/DaemonClient.cpp");
    let header = include_str!("../../../../panel/src/DaemonClient.h");
    for method in METHODS {
        let plain = format!("invoke(QStringLiteral(\"{method}\")");
        assert!(!panel.contains(&plain), "the panel calls {method} with the 5-second wait");
    }
    for method in ["Approve", "ReleaseKillSwitch", "SetConfig", "SetRemoteAccess", "StartPairing", "RevokeDevice", "Undo",
                   "AnswerSecret", "RemoveSecret", "RunSetup", "Confirm"] {
        let long = format!("confirmed(QStringLiteral(\"{method}\")");
        let longer = format!("confirmedFor(kUndoWaitMs, QStringLiteral(\"{method}\")");
        assert!(panel.contains(&long) || panel.contains(&longer), "the panel does not call {method} through its long wait");
    }
    let wait_ms: u64 = header
        .split("kConfirmWaitMs = ")
        .nth(1)
        .and_then(|rest| rest.split(';').next())
        .and_then(|n| n.trim().parse().ok())
        .expect("DaemonClient.h names kConfirmWaitMs");
    assert!(wait_ms > nisse_daemon::confirm::WAIT.as_millis() as u64 + 10_000, "{wait_ms}");
}

// N-812d (review of N-812a): the password is kept a few minutes for the panel, so while it is the AI could click the panel's own
// person-only controls with the screen tools. While the AI uses the screen (the screen service's fresh mark), a confirmed method
// is refused in words; the person tries again a few seconds later.
#[test]
fn a_confirmed_method_is_refused_while_the_ai_uses_the_screen() {
    use nisse_daemon::confirm::screen_free;
    assert!(screen_free(false).is_ok());
    let no = screen_free(true).unwrap_err();
    assert!(no.contains("screen") && no.ends_with('.'), "{no}");
}
