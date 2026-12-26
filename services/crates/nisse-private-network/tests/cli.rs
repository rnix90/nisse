// SPDX-License-Identifier: GPL-2.0-or-later
//! N-928: the command as it is run, with stand-in programs first on the PATH.
use std::io::Write;
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;
use std::process::{Command, Stdio};

fn scratch(name: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("nisse-pn-cli-{}-{name}", std::process::id()));
    let _ = std::fs::remove_dir_all(&d);
    std::fs::create_dir_all(d.join("bin")).unwrap();
    d
}

fn fake(dir: &PathBuf, name: &str, body: &str) {
    let p = dir.join("bin").join(name);
    std::fs::write(&p, format!("#!/bin/sh\n{body}\n")).unwrap();
    std::fs::set_permissions(&p, std::fs::Permissions::from_mode(0o755)).unwrap();
}

fn run(dir: &PathBuf, args: &[&str], stdin: &str) -> (i32, String, String) {
    let path = format!("{}:{}", dir.join("bin").display(), std::env::var("PATH").unwrap_or_default());
    let mut c = Command::new(env!("CARGO_BIN_EXE_nisse-private-network"))
        .args(args)
        .env("PATH", path)
        .env("XDG_CONFIG_HOME", dir.join("config"))
        .env("NISSE_PRIVATE_NETWORK_FILE", dir.join("system-pick"))
        .env("NISSE_PRIVATE_NETWORK_WAIT", "3")
        .env("STUB", dir)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .unwrap();
    c.stdin.take().unwrap().write_all(stdin.as_bytes()).unwrap();
    let o = c.wait_with_output().unwrap();
    (o.status.code().unwrap_or(-1), String::from_utf8_lossy(&o.stdout).into(), String::from_utf8_lossy(&o.stderr).into())
}

#[test]
fn status_follows_the_pick_and_the_program() {
    let d = scratch("status");
    let (_, out, _) = run(&d, &["status"], "");
    assert!(out.contains("\"state\":\"not-picked\""), "{out}");
    assert_eq!(run(&d, &["pick", "tailscale"], "").0, 0);
    assert_eq!(run(&d, &["pick"], "").1.trim(), "tailscale");
    assert_eq!(run(&d, &["pick", "nonsense"], "").0, 1);
    fake(&d, "tailscale", "echo '{\"BackendState\":\"NeedsLogin\"}'");
    let (_, out, _) = run(&d, &["status"], "");
    assert!(out.contains("\"state\":\"signed-out\"") && out.contains("\"pick\":\"tailscale\""), "{out}");
}

#[test]
fn a_vpn_file_is_imported_picks_the_vpn_and_travels_in_the_bundle() {
    let d = scratch("file");
    fake(&d, "nmcli", "case \"$*\" in *import*) echo added; exit 0;; *'-f NAME connection show'*) exit 0;; esac\nexit 0");
    let f = d.join("office.conf");
    std::fs::write(&f, "[Interface]\nPrivateKey = AAAA\n\n[Peer]\nPublicKey = BBBB\n").unwrap();
    let (code, out, err) = run(&d, &["import-file", f.to_str().unwrap()], "");
    assert_eq!(code, 0, "{err}");
    assert!(out.contains("office was added."), "{out}");
    assert_eq!(run(&d, &["pick"], "").1.trim(), "vpn");
    let (_, bundle, _) = run(&d, &["export"], "");
    assert!(bundle.contains("\"name\":\"office\"") && bundle.contains("PrivateKey"), "{bundle}");
    // another computer
    let e = scratch("file-to");
    fake(&e, "nmcli", "exit 0");
    let (code, report, err) = run(&e, &["import"], &bundle);
    assert_eq!(code, 0, "{err}");
    assert!(report.contains("\"imported\":[\"office\"]"), "{report}");
    assert_eq!(run(&e, &["pick"], "").1.trim(), "vpn");
}

#[test]
fn the_team_and_the_key_go_to_the_wallet_on_standard_input_and_never_to_an_argument() {
    let d = scratch("secrets");
    fake(&d, "secret-tool", "echo \"$*\" >> \"$0.calls\"; cat > \"$0.stdin\"");
    assert_eq!(run(&d, &["set-team"], "acme-corp\n").0, 0);
    let calls = std::fs::read_to_string(d.join("bin/secret-tool.calls")).unwrap();
    assert!(calls.contains("private-network-team") && !calls.contains("acme-corp"), "{calls}");
    assert_eq!(std::fs::read_to_string(d.join("bin/secret-tool.stdin")).unwrap(), "acme-corp");
    assert_eq!(run(&d, &["set-key"], "").0, 1, "an empty key is refused");
}

// Bert's mini PC, 2026-12-26: the first login asked for the administrator's password to start a service that was already running, and never asked for the team. The
// stand-in is the real warp-cli of 2026.9 as far as it matters: `registration new [ORGANIZATION]`, no `teams-enroll`, and a team's registration that arrives only when the
// browser is done.
const WARP: &str = r#"echo "$*" >> "$STUB/warp-calls"
case "$*" in
    *"registration show") [ -e "$STUB/registered" ] || { echo 'Error: Missing registration. Try running: "warp-cli registration new"'; exit 1; } ;;
    *"registration new") touch "$STUB/registered"; echo Success ;;
    *"registration new "*) [ -e "$STUB/nobody-signs-in" ] || (sleep 1; touch "$STUB/registered") >/dev/null 2>&1 & echo "A browser window should open." ;;
    *status) [ -e "$STUB/registered" ] && echo "Status update: Disconnected" || { echo "Status update: Unable"; echo "Reason: Registration Missing due to: Daemon Startup"; } ;;
    *connect) [ -e "$STUB/registered" ] && echo Success ;;
    *) echo "error: unrecognized subcommand"; exit 2 ;;
esac"#;

fn calls(d: &PathBuf, what: &str) -> String {
    std::fs::read_to_string(d.join(what)).unwrap_or_default()
}

fn warp(name: &str, running: bool) -> PathBuf {
    let d = scratch(name);
    run(&d, &["pick", "warp"], "");
    fake(&d, "warp-cli", WARP);
    fake(&d, "systemctl", if running { "exit 0" } else { "exit 3" });
    fake(&d, "pkexec", "echo \"$*\" >> \"$STUB/pkexec-calls\"");
    fake(&d, "secret-tool", "exit 1");
    d
}

#[test]
fn warp_that_is_already_running_asks_for_no_password() {
    let d = warp("warp-running", true);
    let (code, _, err) = run(&d, &["connect"], "");
    assert_eq!(code, 0, "{err}");
    assert_eq!(calls(&d, "pkexec-calls"), "");
    assert!(calls(&d, "warp-calls").contains("--accept-tos registration new\n"));
    let e = warp("warp-stopped", false);
    assert_eq!(run(&e, &["connect"], "").0, 0);
    assert_eq!(calls(&e, "pkexec-calls"), "systemctl enable --now warp-svc\n");
}

#[test]
fn warp_that_is_not_installed_says_so_and_asks_for_no_password() {
    let d = warp("warp-missing", false);
    std::fs::remove_file(d.join("bin/warp-cli")).unwrap();
    let (code, _, err) = run(&d, &["connect"], "");
    assert_eq!(code, 1);
    assert!(err.contains("not installed"), "{err}");
    assert_eq!(calls(&d, "pkexec-calls"), "");
}

#[test]
fn a_team_is_registered_by_name_and_the_connection_waits_for_the_browser() {
    let d = warp("warp-team", true);
    let (code, _, err) = run(&d, &["connect", "--team", "acme"], "");
    assert_eq!(code, 0, "{err}");
    let said = calls(&d, "warp-calls");
    assert!(said.contains("--accept-tos registration new acme\n") && !said.contains("teams-enroll"), "{said}");
    assert!(said.trim_end().ends_with("--accept-tos connect"), "connected after the sign-in, not before: {said}");
    // the team name from the wallet does the same
    let e = warp("warp-wallet", true);
    fake(&e, "secret-tool", "case \"$*\" in *private-network-team*) printf acme-wallet ;; *) exit 1 ;; esac");
    assert_eq!(run(&e, &["connect"], "").0, 0);
    assert!(calls(&e, "warp-calls").contains("registration new acme-wallet\n"));
    // an empty name is WARP without a team, whatever the wallet has
    let f = warp("warp-none", true);
    fake(&f, "secret-tool", "printf acme-wallet");
    assert_eq!(run(&f, &["connect", "--team", ""], "").0, 0);
    assert!(calls(&f, "warp-calls").contains("registration new\n"));
}

#[test]
fn a_sign_in_nobody_finishes_is_said_plainly() {
    let d = warp("warp-nobody", true);
    std::fs::write(d.join("nobody-signs-in"), "").unwrap();
    let (code, _, err) = run(&d, &["connect", "--team", "acme"], "");
    assert_eq!(code, 1);
    assert!(err.contains("The sign-in did not finish."), "{err}");
    assert!(!calls(&d, "warp-calls").contains("connect\n"));
    assert_eq!(run(&d, &["connect", "--team", "-rf x"], "").0, 1, "a name that is no team name is refused");
}

#[test]
fn whether_warp_is_signed_in_is_an_exit_code() {
    let d = warp("warp-condition", true);
    assert_eq!(run(&d, &["warp-signed-in"], "").0, 1);
    std::fs::write(d.join("registered"), "").unwrap();
    assert_eq!(run(&d, &["warp-signed-in"], "").0, 0);
}

#[test]
fn tailscale_asks_once_and_its_key_is_never_an_argument() {
    let d = scratch("tailscale");
    run(&d, &["pick", "tailscale"], "");
    fake(&d, "tailscale", "echo '{\"BackendState\":\"NeedsLogin\"}'");
    fake(&d, "pkexec", "echo \"$*\" >> \"$STUB/pkexec-calls\"; cat > \"$STUB/pkexec-stdin\"");
    fake(&d, "secret-tool", "printf tskey-secret");
    let (code, _, err) = run(&d, &["connect"], "");
    assert_eq!(code, 0, "{err}");
    assert_eq!(calls(&d, "pkexec-calls"), "/usr/libexec/nisse/nisse-tailscale-up\n");
    assert_eq!(calls(&d, "pkexec-stdin"), "tskey-secret");
}
