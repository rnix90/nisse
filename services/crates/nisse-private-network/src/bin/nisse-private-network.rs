// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-private-network: the private network step (N-928), as the person.
//!   status                 {"pick","state","detail"} as JSON; nothing is changed
//!   pick [NAME]            shows the person's pick, or sets it (none, tailscale, warp, vpn)
//!   connect [--team NAME]  brings the pick up (it may print an address to open to sign in, or ask for the administrator's password); an empty NAME is WARP without a team
//!   warp-signed-in         ends well when WARP is signed in (WARP's own window waits for that at login)
//!   disconnect             takes it down
//!   import-file FILE [--name N]   a WireGuard or OpenVPN file the person brought
//!   set-team NAME          the team or organization name, from standard input, to the wallet (never a file)
//!   set-key                an auth key or join code, from standard input, to the wallet
//!   export                 the pick, the VPN files and the proxy settings as JSON (for the setup migration file)
//!   import                 the same JSON on standard input, put in place for this person
//! NISSE_PRIVATE_NETWORK_FILE overrides where setup's pick is recorded (tests).
use std::io::{Read, Write};
use std::path::PathBuf;
use std::process::{Command, ExitCode, Stdio};
use std::time::{Duration, Instant};

use nisse_mcp_core::SystemRunner;
use nisse_private_network::{export_bundle, import_bundle, import_file, status, valid_team, warp_signed_in, Paths, PICKS};

const USAGE: &str = "usage: nisse-private-network status | pick [NAME] | connect [--team NAME] | warp-signed-in | disconnect | import-file FILE [--name N] | set-team | set-key | export | import";

fn fail(text: &str) -> ExitCode {
    eprintln!("nisse-private-network: {text}");
    ExitCode::from(1)
}

fn stdin_text() -> String {
    let mut text = String::new();
    let _ = std::io::stdin().read_to_string(&mut text);
    text.trim_end_matches(['\n', '\r']).to_string()
}

/// Runs a program in this terminal, so its own prompts and addresses reach the person; true when it ended well.
fn here(program: &str, args: &[&str]) -> bool {
    Command::new(program).args(args).status().map(|s| s.success()).unwrap_or(false)
}

/// The same, with `input` on its standard input.
fn with_input(program: &str, args: &[&str], input: &str) -> bool {
    let Ok(mut child) = Command::new(program).args(args).stdin(Stdio::piped()).spawn() else { return false };
    if let Some(mut pipe) = child.stdin.take() {
        let _ = pipe.write_all(input.as_bytes()); // a program that never reads it is not a failure of ours
    }
    child.wait().map(|s| s.success()).unwrap_or(false)
}

fn secret(name: &str) -> Option<String> {
    nisse_secrets::lookup(&mut SystemRunner, name).ok().map(|v| String::from_utf8_lossy(&v).trim().to_string()).filter(|v| !v.is_empty())
}

/// Starts a system service. One that is already running needs nothing, and so asks for no password.
fn start_service(unit: &str) -> bool {
    here("systemctl", &["is-active", "--quiet", unit]) || here("pkexec", &["systemctl", "enable", "--now", unit])
}

/// How long the person has to finish a sign-in in the browser.
fn sign_in_seconds() -> u64 {
    std::env::var("NISSE_PRIVATE_NETWORK_WAIT").ok().and_then(|v| v.parse().ok()).unwrap_or(600)
}

/// Registers WARP. A team's sign-in is done in the browser, and the registration arrives when that is done: `warp-cli` itself returns at once.
fn warp_sign_in(team: Option<String>) -> bool {
    let Some(team) = team else {
        return here("warp-cli", &["--accept-tos", "registration", "new"]);
    };
    if !here("warp-cli", &["--accept-tos", "registration", "new", &team]) {
        return false;
    }
    let until = Instant::now() + Duration::from_secs(sign_in_seconds());
    while Instant::now() < until {
        std::thread::sleep(Duration::from_secs(1));
        if warp_signed_in(&mut SystemRunner, 1, || ()) {
            return true;
        }
    }
    false
}

/// `team` is what the person was asked just now (empty: no team); None takes the name in the wallet, when there is one.
fn connect(paths: &Paths, team: Option<&str>) -> ExitCode {
    let pick = paths.pick();
    if status(pick, &mut SystemRunner).state == "not-installed" {
        return fail(if pick == "warp" { "Cloudflare WARP is not installed." } else { "Tailscale is not installed." });
    }
    let ok = match pick {
        // one program does both steps as root, so the password is asked once; the key goes to its standard input, where no other program can read it
        "tailscale" => with_input("pkexec", &["/usr/libexec/nisse/nisse-tailscale-up"], &secret("private-network-key").unwrap_or_default()),
        "warp" => {
            // who was just asked for a team name was found signed out a moment ago: no need to give the service time to know better
            let tries = if team.is_some() { 1 } else { 10 };
            let team = team.map(str::to_string).or_else(|| secret("private-network-team")).filter(|t| !t.is_empty());
            if team.as_deref().is_some_and(|t| !valid_team(t)) {
                return fail("That is not a team name. It has only letters, digits and dashes.");
            }
            if !start_service("warp-svc") {
                return fail("Cloudflare WARP could not be started.");
            }
            if !warp_signed_in(&mut SystemRunner, tries, || std::thread::sleep(Duration::from_secs(1))) && !warp_sign_in(team) {
                return fail("The sign-in did not finish.");
            }
            here("warp-cli", &["--accept-tos", "connect"])
        }
        "vpn" => {
            let list = Command::new("nmcli").args(["-t", "-f", "NAME,TYPE", "connection", "show"]).output().map(|o| String::from_utf8_lossy(&o.stdout).into_owned()).unwrap_or_default();
            let first = list.lines().find_map(|l| l.rsplit_once(':').filter(|(_, t)| *t == "wireguard" || *t == "vpn").map(|(n, _)| n.replace("\\:", ":")));
            match first {
                Some(name) => here("nmcli", &["connection", "up", &name]),
                None => return fail("No VPN file has been imported yet. Add one with nisse-private-network import-file FILE."),
            }
        }
        _ => return fail("No private network was picked."),
    };
    if ok {
        ExitCode::SUCCESS
    } else {
        fail("It did not connect.")
    }
}

fn disconnect(paths: &Paths) -> ExitCode {
    let ok = match paths.pick() {
        "tailscale" => here("pkexec", &["tailscale", "down"]),
        "warp" => here("warp-cli", &["--accept-tos", "disconnect"]),
        "vpn" => {
            let active = Command::new("nmcli").args(["-t", "-f", "NAME,TYPE", "connection", "show", "--active"]).output().map(|o| String::from_utf8_lossy(&o.stdout).into_owned()).unwrap_or_default();
            let mut any = false;
            let mut all_ok = true;
            for l in active.lines() {
                if let Some((n, t)) = l.rsplit_once(':') {
                    if t == "wireguard" || t == "vpn" {
                        any = true;
                        all_ok &= here("nmcli", &["connection", "down", &n.replace("\\:", ":")]);
                    }
                }
            }
            any && all_ok
        }
        _ => return fail("No private network was picked."),
    };
    if ok {
        ExitCode::SUCCESS
    } else {
        fail("It did not disconnect.")
    }
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let paths = Paths::from_env();
    match args.first().map(String::as_str) {
        Some("status") => {
            let s = status(paths.pick(), &mut SystemRunner);
            println!("{}", serde_json::json!({"pick": s.pick, "state": s.state, "detail": s.detail}));
            ExitCode::SUCCESS
        }
        Some("pick") => match args.get(1) {
            None => {
                println!("{}", paths.pick());
                ExitCode::SUCCESS
            }
            Some(name) if PICKS.contains(&name.as_str()) => {
                if std::fs::create_dir_all(&paths.config).is_err() || std::fs::write(paths.config.join("private-network"), format!("{name}\n")).is_err() {
                    return fail("The pick could not be saved.");
                }
                ExitCode::SUCCESS
            }
            Some(_) => fail("The picks are none, tailscale, warp and vpn."),
        },
        Some("connect") => match args.get(1).map(String::as_str) {
            None => connect(&paths, None),
            Some("--team") if args.len() == 3 => connect(&paths, Some(args[2].trim())),
            _ => fail(USAGE),
        },
        Some("warp-signed-in") => {
            if warp_signed_in(&mut SystemRunner, 15, || std::thread::sleep(Duration::from_secs(1))) {
                ExitCode::SUCCESS
            } else {
                ExitCode::from(1)
            }
        }
        Some("disconnect") => disconnect(&paths),
        Some("import-file") => {
            let Some(file) = args.get(1) else { return fail(USAGE) };
            let name = args.iter().position(|a| a == "--name").and_then(|i| args.get(i + 1)).map(String::as_str);
            match import_file(&paths, &PathBuf::from(file), name, &mut SystemRunner) {
                Ok(n) => {
                    // a person who brings a VPN file has picked the VPN
                    if paths.pick() == "none" {
                        let _ = std::fs::create_dir_all(&paths.config);
                        let _ = std::fs::write(paths.config.join("private-network"), "vpn\n");
                    }
                    println!("{n} was added.");
                    ExitCode::SUCCESS
                }
                Err(e) => fail(&e),
            }
        }
        Some(which @ ("set-team" | "set-key")) => {
            let name = if *which == *"set-team" { "private-network-team" } else { "private-network-key" };
            match nisse_secrets::store(&mut SystemRunner, name, stdin_text().as_bytes()) {
                Ok(()) => ExitCode::SUCCESS,
                Err(e) => fail(&e),
            }
        }
        Some("export") => match export_bundle(&paths) {
            Ok(b) => {
                println!("{b}");
                ExitCode::SUCCESS
            }
            Err(e) => fail(&e),
        },
        Some("import") => {
            let bundle: serde_json::Value = match serde_json::from_str(&stdin_text()) {
                Ok(v) => v,
                Err(e) => return fail(&format!("that is not a private network bundle: {e}")),
            };
            let r = import_bundle(&paths, &bundle, &mut SystemRunner);
            println!(
                "{}",
                serde_json::json!({"imported": r.imported, "skipped": r.skipped, "failed": r.failed.iter().map(|(n, w)| serde_json::json!({"name": n, "why": w})).collect::<Vec<_>>()})
            );
            ExitCode::SUCCESS
        }
        _ => {
            eprintln!("{USAGE}");
            ExitCode::from(2)
        }
    }
}
