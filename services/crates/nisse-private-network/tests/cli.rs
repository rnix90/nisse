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
