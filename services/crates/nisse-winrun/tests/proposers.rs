// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927i: the three real helpers of the doctor's AI part, against stand-in programs for curl, claude and kdialog (nothing is reached over a network).
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};

use nisse_winrun::{local_proposer_from, ClaudeProposer, Consent, KdialogConsent, OllamaProposer, Proposer, CLOUD_NOTICE};

fn scratch(name: &str) -> PathBuf {
    let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("proposers-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn script(dir: &Path, name: &str, body: &str) -> PathBuf {
    let p = dir.join(name);
    fs::write(&p, format!("#!/bin/sh\n{body}\n")).unwrap();
    fs::set_permissions(&p, fs::Permissions::from_mode(0o755)).unwrap();
    p
}

#[test]
fn the_local_model_is_asked_on_its_own_address_with_the_prompt_and_nothing_cached() {
    let d = scratch("ollama");
    let curl = script(&d, "curl", &format!("echo \"$*\" > '{0}/args'\ncat > '{0}/body'\necho '{{\"response\":\"{{\\\"fix\\\":\\\"none\\\"}}\"}}'", d.display()));
    let p = OllamaProposer::new("http://127.0.0.1:11434/", "qwen3-vl:2b-instruct").with_curl(curl);
    assert_eq!(p.ask("a prompt").unwrap(), "{\"fix\":\"none\"}");
    let args = fs::read_to_string(d.join("args")).unwrap();
    assert!(args.starts_with("-q "), "the person's .curlrc does not apply: {args}");
    assert!(args.contains("http://127.0.0.1:11434/api/generate"), "the trailing slash is not doubled: {args}");
    assert!(args.contains("--proto =http,https") && args.contains("--noproxy"), "{args}");
    let body: serde_json::Value = serde_json::from_str(&fs::read_to_string(d.join("body")).unwrap()).unwrap();
    assert_eq!(body["model"], "qwen3-vl:2b-instruct");
    assert_eq!(body["prompt"], "a prompt");
    assert_eq!(body["stream"], false);
    assert_eq!(body["format"], "json");
    assert_eq!(body["options"]["temperature"], 0);
}

#[test]
fn a_local_model_that_cannot_be_reached_or_answers_nonsense_is_an_error_not_a_fix() {
    let d = scratch("ollama-bad");
    let down = script(&d, "down", "echo 'curl: (7) Failed to connect' >&2\nexit 7");
    assert!(OllamaProposer::new("http://127.0.0.1:1", "m").with_curl(down).ask("x").unwrap_err().contains("Failed to connect"));
    let nonsense = script(&d, "nonsense", "echo 'not json'");
    assert!(OllamaProposer::new("http://127.0.0.1:1", "m").with_curl(nonsense).ask("x").is_err());
    let notext = script(&d, "notext", "echo '{\"done\":true}'");
    assert!(OllamaProposer::new("http://127.0.0.1:1", "m").with_curl(notext).ask("x").is_err());
    assert!(OllamaProposer::new("http://127.0.0.1:1", "m").with_curl(d.join("no-such-curl")).ask("x").is_err());
}

#[test]
fn the_cloud_helper_gives_the_prompt_on_standard_input_and_switches_every_tool_off() {
    let d = scratch("claude");
    let claude = script(&d, "claude", &format!("echo \"$*\" > '{0}/args'\ncat > '{0}/stdin'\necho '{{\"fix\":\"none\"}}'", d.display()));
    let out = ClaudeProposer::new().with_program(claude).ask("the prompt").unwrap();
    assert_eq!(out.trim(), "{\"fix\":\"none\"}");
    assert_eq!(fs::read_to_string(d.join("stdin")).unwrap(), "the prompt", "never on a command line other users can see");
    let args = fs::read_to_string(d.join("args")).unwrap();
    assert!(args.starts_with("-p --output-format text --tools"), "{args}");
    assert!(!args.contains("the prompt"));
}

#[test]
fn a_cloud_helper_that_is_signed_out_or_missing_is_an_error() {
    let d = scratch("claude-bad");
    let out = script(&d, "claude", "echo 'Not signed in' >&2\nexit 1");
    assert!(ClaudeProposer::new().with_program(out).ask("x").unwrap_err().contains("Not signed in"));
    assert!(ClaudeProposer::new().with_program(d.join("none")).ask("x").is_err());
}

/// 2026-12-26: a computer where nobody had signed in to Claude asked whether to send the log to it.
#[test]
fn the_cloud_helper_is_there_only_when_somebody_is_signed_in() {
    let d = scratch("claude-status");
    let yes = script(&d, "yes", &format!("echo \"$*\" > '{}/args'", d.display()));
    assert!(ClaudeProposer::new().with_program(yes).available());
    assert_eq!(fs::read_to_string(d.join("args")).unwrap().trim(), "auth status");
    assert!(!ClaudeProposer::new().with_program(script(&d, "no", "exit 1")).available());
    assert!(!ClaudeProposer::new().with_program(d.join("none")).available());
}

#[test]
fn the_notice_says_where_the_log_goes_and_the_dialog_is_a_yes_only_when_it_says_yes() {
    assert!(CLOUD_NOTICE.is_ascii() && CLOUD_NOTICE.contains("company") && CLOUD_NOTICE.contains("file and folder names") && CLOUD_NOTICE.trim_end().ends_with('?'));
    let d = scratch("kdialog");
    let yes = script(&d, "yes", &format!("echo \"$*\" > '{}/args'\nexit 0", d.display()));
    assert!(KdialogConsent::new().with_program(yes).allow_cloud(Path::new("/x/a.exe")));
    assert!(fs::read_to_string(d.join("args")).unwrap().contains("--yesno"));
    let no = script(&d, "no", "exit 1");
    assert!(!KdialogConsent::new().with_program(no).allow_cloud(Path::new("/x/a.exe")));
    let closed = script(&d, "closed", "exit 255");
    assert!(!KdialogConsent::new().with_program(closed).allow_cloud(Path::new("/x/a.exe")));
    assert!(!KdialogConsent::new().with_program(d.join("none")).allow_cloud(Path::new("/x/a.exe")), "no dialog program is a no");
}

const CONFIG: &str = r#"
main = "max"
offline = "local"

[[backends]]
name = "max"
kind = "max"

[[backends]]
name = "local"
kind = "ollama"
base_url = "http://127.0.0.1:11434"
model = "qwen3-vl:2b-instruct"
"#;

#[test]
fn the_local_model_is_the_offline_backend_of_the_config_the_person_has_else_the_systems() {
    let d = scratch("config");
    let curl = script(&d, "curl", &format!("echo \"$*\" > '{0}/args'\ncat > '{0}/body'\necho '{{\"response\":\"x\"}}'", d.display()));
    let user = d.join("user.toml");
    let system = d.join("system.toml");
    assert!(local_proposer_from(&user, &system).is_none(), "no config: no local model");
    fs::write(&system, CONFIG).unwrap();
    let p = local_proposer_from(&user, &system).expect("the system's");
    p.with_curl(curl.clone()).ask("q").unwrap();
    assert!(fs::read_to_string(d.join("args")).unwrap().contains("http://127.0.0.1:11434/api/generate"));
    // the person's own file wins, and one with no offline backend means none (their choice, not the system's)
    fs::write(&user, "main = \"max\"\n\n[[backends]]\nname = \"max\"\nkind = \"max\"\n").unwrap();
    assert!(local_proposer_from(&user, &system).is_none());
    // a damaged one is none, never a crash
    fs::write(&user, "this is [not toml").unwrap();
    assert!(local_proposer_from(&user, &system).is_none());
}
