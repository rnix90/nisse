// SPDX-License-Identifier: GPL-2.0-or-later
//! N-706: the secret tools. The model never gets a value: it lists names, asks the person for a new secret through the panel,
//! and runs a command with one, whose output comes back with every copy of the value masked.

use nisse_mcp_core::FakeRunner;
use serde_json::json;

fn call(name: &str, input: serde_json::Value, run: &mut FakeRunner) -> Result<serde_json::Value, String> {
    nisse_tools::registry().find(name).unwrap_or_else(|| panic!("no tool {name}")).call(&input, run)
}

#[test]
fn the_ledger_is_listed_without_values() {
    let mut fake = FakeRunner::default();
    fake.answer("busctl", 1, "", "no wallet here");
    fake.answer("nmcli", 0, "", "");
    fake.answer("gpg", 0, "", "");
    let out = call("list_secrets", json!({}), &mut fake).unwrap();
    for area in ["nisse", "wallet", "wifi", "keys", "browser", "errors"] {
        assert!(out.get(area).is_some(), "no {area} in {out}");
    }
}

#[test]
fn asking_for_a_secret_goes_to_the_person_through_the_daemon() {
    std::env::set_var("NISSE_SESSION", "s-42");
    let mut fake = FakeRunner::default();
    // busctl, not gdbus: busctl takes each argument as a plain string of the given signature, gdbus parses GVariant text.
    // The ask returns an id at once and the wait is in slices of a minute: one call blocking for the whole wait can be cut
    // off by the bus (as for approvals, nisse-guard-hook)
    let bus = "busctl --user --json=short --timeout=90 call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1";
    fake.answer(&format!("{bus} RequestSecret"), 0, r#"{"type":"s","data":["ask-1"]}"#, "");
    fake.answer(&format!("{bus} WaitSecret"), 0, r#"{"type":"s","data":["stored"]}"#, "");
    let out = call("ask_secret", json!({"name": "github-token", "why": "To push to your repository."}), &mut fake).unwrap();
    assert_eq!(out["answer"], "stored");
    assert_eq!(
        fake.ran(),
        [
            format!("{bus} RequestSecret sss github-token To push to your repository. s-42"),
            format!("{bus} WaitSecret su ask-1 60")
        ]
    );
    assert!(call("ask_secret", json!({"name": "Bad Name", "why": "x"}), &mut FakeRunner::default()).is_err());
}

#[test]
fn a_command_gets_the_secret_in_its_environment_and_the_output_is_masked() {
    let mut fake = FakeRunner::default();
    fake.answer("secret-tool lookup nisse-secret github-token", 0, "ghp_s3cret", "");
    fake.answer("sh -c", 0, "logged in with ghp_s3cret\n", "warning: ghp_s3cret is old\n");
    let out = call(
        "run_with_secret",
        json!({"name": "github-token", "command": "gh auth status", "env": "GH_TOKEN"}),
        &mut fake,
    )
    .unwrap();
    assert_eq!(out["exit"], 0);
    let text = out.to_string();
    assert!(!text.contains("ghp_s3cret"), "{text}");
    assert!(out["stdout"].as_str().unwrap().contains("[secret]"));
    let ran = fake.ran();
    assert!(ran.iter().all(|l| !l.contains("ghp_s3cret")), "the value was on a command line: {ran:?}");
    assert!(ran[1].contains("GH_TOKEN") && ran[1].ends_with("gh auth status"), "{ran:?}");
    assert_eq!(fake.stdin.iter().flatten().last().unwrap().as_slice(), b"ghp_s3cret");
}

#[test]
fn a_command_can_read_the_secret_on_stdin_instead() {
    let mut fake = FakeRunner::default();
    fake.answer("secret-tool lookup nisse-secret wifi-home", 0, "hunter22", "");
    fake.answer("sh -c", 0, "ok\n", "");
    call("run_with_secret", json!({"name": "wifi-home", "command": "nmcli --ask connection up Home"}), &mut fake).unwrap();
    assert_eq!(fake.ran()[1], "sh -c nmcli --ask connection up Home");
    assert_eq!(fake.stdin.iter().flatten().last().unwrap().as_slice(), b"hunter22");
}

#[test]
fn a_bad_variable_or_an_unknown_secret_is_refused() {
    let mut fake = FakeRunner::default();
    fake.answer("secret-tool lookup nisse-secret nobody", 1, "", "");
    let err = call("run_with_secret", json!({"name": "nobody", "command": "true"}), &mut fake).unwrap_err();
    assert!(err.contains("nobody"), "{err}");
    let mut fake = FakeRunner::default();
    fake.answer("secret-tool lookup", 0, "v", "");
    for bad in ["lower", "A B", "1X", "PATH=x"] {
        assert!(call("run_with_secret", json!({"name": "x", "command": "true", "env": bad}), &mut fake).is_err(), "{bad}");
    }
}

#[test]
fn the_tools_are_named_for_the_guard() {
    assert_eq!(nisse_tools::secrets::RUN, "run_with_secret");
}

// Review of Milestone 2 (finding 11): the value goes into the variable exactly, trailing newlines too.
#[test]
fn the_secret_reaches_the_command_exactly() {
    use std::io::Write;
    let mut child = std::process::Command::new("sh")
        .args(["-c", nisse_tools::secrets::WITH_ENV, "sh", "NISSE_TEST_SECRET", "printf '%s' \"$NISSE_TEST_SECRET\""])
        .stdin(std::process::Stdio::piped())
        .stdout(std::process::Stdio::piped())
        .spawn()
        .unwrap();
    child.stdin.take().unwrap().write_all(b"a b\n\n").unwrap();
    let out = child.wait_with_output().unwrap();
    assert_eq!(out.stdout, b"a b\n\n");
}
