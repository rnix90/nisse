// SPDX-License-Identifier: GPL-2.0-or-later
//! N-604: the service tools against a fake runner: system services through sudo, the person's own without it, plain unit names
//! only, and the protected list (stopping what nisse or the session depends on is held; starting never is).

use nisse_mcp_core::{FakeRunner, Guard};
use nisse_tools::registry;
use serde_json::json;

fn call(name: &str, input: serde_json::Value, fake: &mut FakeRunner) -> Result<serde_json::Value, String> {
    registry().find(name).unwrap_or_else(|| panic!("no tool {name}")).call(&input, fake)
}

#[test]
fn list_reads_systemctl_json() {
    let mut fake = FakeRunner::default();
    fake.answer(
        "systemctl list-units",
        0,
        r#"[{"unit":"sshd.service","load":"loaded","active":"inactive","sub":"dead","description":"OpenSSH server daemon"}]"#,
        "",
    );
    fake.answer("systemctl list-unit-files", 0, r#"[{"unit_file":"sshd.service","state":"disabled","preset":"disabled"}]"#, "");
    let out = call("list_services", json!({}), &mut fake).unwrap();
    assert_eq!(out["services"][0]["unit"], "sshd.service");
    assert_eq!(out["services"][0]["active"], "inactive");
    // a service that was never started is not loaded, so whether it is on at boot comes from the unit files (tools_check)
    assert_eq!(out["unit_files"][0]["state"], "disabled");
    assert_eq!(
        fake.ran(),
        ["systemctl list-units --type=service --all --no-pager --output=json",
         "systemctl list-unit-files --type=service --no-pager --output=json"]
    );
}

#[test]
fn a_system_change_goes_through_sudo_and_a_user_one_does_not() {
    let mut fake = FakeRunner::default();
    fake.answer("sudo systemctl start", 0, "", "");
    fake.answer("systemctl --user restart", 0, "", "");
    call("change_service", json!({"unit": "sshd.service", "action": "start"}), &mut fake).unwrap();
    call("change_service", json!({"unit": "pipewire.service", "action": "restart", "scope": "user"}), &mut fake).unwrap();
    assert_eq!(fake.ran(), ["sudo systemctl start -- sshd.service", "systemctl --user restart -- pipewire.service"]);
}

#[test]
fn only_known_actions_and_plain_unit_names_run() {
    for (unit, action) in [("sshd.service", "kill"), ("-x", "start"), ("a/b.service", "start"), ("", "stop")] {
        let mut fake = FakeRunner::default();
        assert!(call("change_service", json!({"unit": unit, "action": action}), &mut fake).is_err(), "{unit} {action}");
        assert!(fake.ran().is_empty(), "{unit} {action}");
    }
}

#[test]
fn stopping_what_nisse_or_the_session_depends_on_is_held_starting_it_is_not() {
    let reg = registry();
    for unit in ["NetworkManager.service", "nisse-screen.service", "snapper-timeline.timer", "dbus-broker.service", "polkit.service", "display-manager.service", "user@1000.service", "user-runtime-dir@1000.service", "sddm.service"] {
        for action in ["stop", "disable", "restart", "mask"] {
            match reg.guard("change_service", &json!({"unit": unit, "action": action})) {
                Some(Guard::Held { class, reason }) => {
                    assert_eq!(class, "protected");
                    assert!(reason.contains(unit), "{reason}");
                }
                other => panic!("{unit} {action}: {other:?}"),
            }
        }
        assert_eq!(reg.guard("change_service", &json!({"unit": unit, "action": "start"})), Some(Guard::Free));
    }
    assert_eq!(reg.guard("change_service", &json!({"unit": "sshd.service", "action": "stop"})), Some(Guard::Free));
    // the user's own nisse daemon is protected too
    assert!(matches!(
        reg.guard("change_service", &json!({"unit": "nisse-daemon.service", "action": "stop", "scope": "user"})),
        Some(Guard::Held { .. })
    ));
}

#[test]
fn a_failure_says_what_systemctl_said() {
    let mut fake = FakeRunner::default();
    fake.answer("sudo systemctl start", 5, "", "Failed to start nope.service: Unit nope.service not found.\n");
    let err = call("change_service", json!({"unit": "nope.service", "action": "start"}), &mut fake).unwrap_err();
    assert!(err.contains("not found"), "{err}");
}
