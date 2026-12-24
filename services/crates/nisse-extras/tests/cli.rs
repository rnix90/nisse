// SPDX-License-Identifier: GPL-2.0-or-later
//! N-507d: the `nisse-extras` command as nisse-choices and the wizard run it, against stand-in programs.
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Output};

struct Env {
    dir: PathBuf,
}

const GOOGLE_FP: &str = "EB4C1BFD4F042F6DDDCCEC917721F63BD38B4796";

impl Env {
    fn new(name: &str) -> Env {
        let dir = std::env::temp_dir().join(format!("nisse-extras-cli-{}-{name}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(dir.join("bin")).unwrap();
        let e = Env { dir };
        // curl writes a key file; gpg prints the Google fingerprint (the catalog pins it); dnf and rpm log what they were asked
        e.script(
            "curl",
            "while [ $# -gt 0 ]; do [ \"$1\" = -o ] && out=\"$2\"; shift; done; echo key > \"$out\"\n",
        );
        e.script(
            "gpg",
            &format!("echo 'pub:-:4096:1:AAAA:1:::-:::scESC:'; echo 'fpr:::::::::{GOOGLE_FP}:'\n"),
        );
        // like dnf5 it refuses a bare "--" (N-306i)
        e.script("dnf", "echo \"dnf $*\" >> \"$NISSE_LOG\"\nfor a in \"$@\"; do [ \"$a\" = \"--\" ] && { echo 'Unknown argument \"--\"' >&2; exit 2; }; done\n[ -n \"$NISSE_DNF_FAIL\" ] && { echo 'Failed to download metadata' >&2; exit 1; }\nexit 0\n");
        e.script("rpm", "exit 1\n");
        e
    }

    fn script(&self, name: &str, body: &str) {
        let p = self.dir.join("bin").join(name);
        fs::write(&p, format!("#!/bin/sh\n{body}")).unwrap();
        fs::set_permissions(&p, fs::Permissions::from_mode(0o755)).unwrap();
    }

    fn catalog() -> PathBuf {
        Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-extras/extras.d")
    }

    fn run(&self, args: &[&str], fail_dnf: bool) -> Output {
        let mut c = Command::new(env!("CARGO_BIN_EXE_nisse-extras"));
        c.args(args)
            .env("NISSE_EXTRAS_DIR", Self::catalog())
            .env("NISSE_EXTRAS_ROOT", self.dir.join("root"))
            .env("NISSE_EXTRAS_BIN", self.dir.join("bin"))
            .env("NISSE_LOG", self.dir.join("log"));
        if fail_dnf {
            c.env("NISSE_DNF_FAIL", "1");
        }
        c.output().unwrap()
    }

    fn log(&self) -> String {
        fs::read_to_string(self.dir.join("log")).unwrap_or_default()
    }
}

fn out(o: &Output) -> String {
    String::from_utf8_lossy(&o.stdout).trim().to_string()
}

fn err(o: &Output) -> String {
    String::from_utf8_lossy(&o.stderr).trim().to_string()
}

#[test]
fn validate_accepts_the_shipped_catalog() {
    let e = Env::new("validate");
    let o = e.run(&["validate"], false);
    assert!(o.status.success(), "{}", err(&o));
    assert!(out(&o).contains("13 options"), "{}", out(&o));
}

#[test]
fn list_gives_json_with_terms_and_what_is_installed() {
    let e = Env::new("list");
    let o = e.run(&["list"], false);
    assert!(o.status.success(), "{}", err(&o));
    let v: serde_json::Value = serde_json::from_str(&out(&o)).unwrap();
    let items = v["items"].as_array().unwrap();
    assert_eq!(items.len(), 13);
    assert_eq!(items[3]["id"], "chrome");
    assert_eq!(items[3]["accept"], true);
    assert!(items[3]["terms"].as_str().unwrap().contains("Terms of Service"));
    assert_eq!(items[3]["installed"], false);
    assert_eq!(items[6]["id"], "nvidia");
    assert!(items[6]["warning"].as_str().unwrap().contains("Secure Boot"));
    assert_eq!(v["reboot"], false);
}

#[test]
fn apply_installs_then_status_reports_it_and_an_empty_list_removes_it() {
    let e = Env::new("cycle");
    assert_eq!(out(&e.run(&["status"], false)), "");
    let o = e.run(&["apply", "chrome"], false);
    assert!(o.status.success(), "{}", err(&o));
    assert!(
        e.log().contains("dnf install -y google-chrome-stable"),
        "{}",
        e.log()
    );
    assert_eq!(out(&e.run(&["status"], false)), "chrome");
    let v: serde_json::Value = serde_json::from_str(&out(&e.run(&["list"], false))).unwrap();
    assert_eq!(v["items"][3]["installed"], true);
    assert!(e.run(&["apply", ""], false).status.success());
    assert!(e
        .log()
        .contains("dnf remove -y --setopt=clean_requirements_on_remove=true google-chrome-stable"));
    assert_eq!(out(&e.run(&["status"], false)), "");
    assert!(!e
        .dir
        .join("root/etc/yum.repos.d/nisse-extras-google-chrome.repo")
        .exists());
}

#[test]
fn a_failed_install_exits_nonzero_names_the_option_and_status_stays_empty() {
    let e = Env::new("fail");
    let o = e.run(&["apply", "chrome"], true);
    assert_eq!(o.status.code(), Some(1));
    assert!(err(&o).contains("chrome"), "{}", err(&o));
    assert!(err(&o).contains("Failed to download metadata"), "{}", err(&o));
    assert_eq!(
        out(&e.run(&["status"], false)),
        "",
        "the answer stays unmet, so the next boot tries again"
    );
}

#[test]
fn a_bad_list_is_refused_with_exit_2() {
    let e = Env::new("badlist");
    for arg in ["nope", "chrome,,steam", "chrome,chrome", "chrome,"] {
        let o = e.run(&["apply", arg], false);
        assert_eq!(o.status.code(), Some(2), "{arg}: {}", err(&o));
    }
    assert!(e.log().is_empty(), "nothing runs for a bad list");
}

#[test]
fn no_command_prints_usage() {
    let e = Env::new("usage");
    let o = e.run(&[], false);
    assert_eq!(o.status.code(), Some(2));
    assert!(err(&o).contains("usage"));
}

#[test]
fn the_group_is_in_the_listing_and_in_apply_and_status() {
    let e = Env::new("group");
    let v: serde_json::Value = serde_json::from_str(&out(&e.run(&["list"], false))).unwrap();
    let group_of = |id: &str| v["items"].as_array().unwrap().iter().find(|i| i["id"] == id).unwrap()["group"].clone();
    assert_eq!(group_of("chrome"), "extras");
    assert_eq!(group_of("stm32"), "boards");
    // a board family: apply it with its group
    let o = e.run(&["apply", "--group", "boards", "stm32"], false);
    assert!(o.status.success(), "{}", err(&o));
    assert!(e.log().contains("dnf install -y arm-none-eabi-gcc-cs arm-none-eabi-gcc-cs-c++ arm-none-eabi-newlib openocd stlink dfu-util"), "{}", e.log());
    assert_eq!(out(&e.run(&["status", "--group", "boards"], false)), "stm32");
    assert_eq!(out(&e.run(&["status"], false)), "", "the plain status is the extras group");
    // the other group's apply leaves it alone
    assert!(e.run(&["apply", ""], false).status.success());
    assert_eq!(out(&e.run(&["status", "--group", "boards"], false)), "stm32");
    // and untick it by its own group
    assert!(e.run(&["apply", "--group", "boards", ""], false).status.success());
    assert!(e.log().contains("dnf remove"), "{}", e.log());
    assert_eq!(out(&e.run(&["status", "--group", "boards"], false)), "");
}

#[test]
fn an_option_of_another_group_or_a_bad_group_is_refused_with_exit_2() {
    let e = Env::new("badgroup");
    for args in [
        vec!["apply", "--group", "extras", "stm32"],
        vec!["apply", "--group", "boards", "chrome"],
        vec!["apply", "--group", "Bad Group", ""],
        vec!["apply", "--group"],
        vec!["status", "--group"],
    ] {
        let o = e.run(&args, false);
        assert_eq!(o.status.code(), Some(2), "{args:?}: {}", err(&o));
    }
    assert!(e.log().is_empty(), "nothing runs for a refused request");
}

#[test]
fn ensure_installs_one_option_and_leaves_what_is_installed_alone() {
    // N-507b: the browser choice installs the browser the person picked without touching the other options
    let e = Env::new("ensure");
    assert!(e.run(&["apply", "steam"], false).status.success());
    let o = e.run(&["ensure", "firefox"], false);
    assert!(o.status.success(), "{}", err(&o));
    assert!(e.log().contains("dnf install -y firefox"), "{}", e.log());
    // the status is what the extras answer installed: a browser the browser choice installed is not part of it (review N-812d)
    assert_eq!(out(&e.run(&["status"], false)), "steam", "steam is still there");
    assert!(
        !e.log().contains("dnf remove"),
        "ensure never removes anything: {}",
        e.log()
    );
}

#[test]
fn ensure_of_an_installed_option_does_nothing() {
    let e = Env::new("ensure-twice");
    assert!(e.run(&["ensure", "firefox"], false).status.success());
    let before = e.log();
    assert!(e.run(&["ensure", "firefox"], false).status.success());
    assert_eq!(e.log(), before, "no second install");
}

#[test]
fn ensure_reports_a_failed_install_and_an_unknown_option() {
    let e = Env::new("ensure-fail");
    let o = e.run(&["ensure", "firefox"], true);
    assert_eq!(o.status.code(), Some(1));
    assert!(err(&o).contains("firefox"), "{}", err(&o));
    assert_eq!(out(&e.run(&["status"], false)), "");
    assert_eq!(e.run(&["ensure", "nonsense"], false).status.code(), Some(2));
}

#[test]
fn firefox_comes_from_fedora_with_no_repository_of_its_own_and_no_terms_to_accept() {
    let e = Env::new("firefox-item");
    let v: serde_json::Value = serde_json::from_str(&out(&e.run(&["list"], false))).unwrap();
    let ff = v["items"].as_array().unwrap().iter().find(|i| i["id"] == "firefox").expect("a firefox option");
    assert_eq!(ff["accept"], false);
    assert_eq!(ff["group"], "extras");
    assert!(ff["source"].as_str().unwrap().contains("Fedora"));
    assert!(!e.dir.join("root/etc/yum.repos.d").exists(), "nothing was written yet");
    assert!(e.run(&["ensure", "firefox"], false).status.success());
    let repos = fs::read_dir(e.dir.join("root/etc/yum.repos.d")).map(|d| d.count()).unwrap_or(0);
    assert_eq!(repos, 0, "no repository file is made for a package Fedora already has");
}

// A retry at boot and a change from Settings can both reach the packages: one waits for the other (N-306h).
#[test]
fn apply_and_ensure_wait_while_another_holds_the_lock() {
    let e = Env::new("lock");
    let dir = e.dir.join("root/var/lib/nisse/extras");
    fs::create_dir_all(&dir).unwrap();
    for args in [["apply", ""], ["ensure", "chrome"]] {
        let held = fs::File::options().create(true).append(true).open(dir.join("lock")).unwrap();
        held.lock().unwrap();
        let mut child = Command::new(env!("CARGO_BIN_EXE_nisse-extras"))
            .args(args)
            .env("NISSE_EXTRAS_DIR", Env::catalog())
            .env("NISSE_EXTRAS_ROOT", e.dir.join("root"))
            .env("NISSE_EXTRAS_BIN", e.dir.join("bin"))
            .env("NISSE_LOG", e.dir.join("log"))
            .spawn()
            .unwrap();
        std::thread::sleep(std::time::Duration::from_millis(800));
        assert!(child.try_wait().unwrap().is_none(), "{args:?} ran beside another");
        drop(held);
        assert!(child.wait().unwrap().code().is_some());
    }
}

// review N-812d: a browser the Web Browser choice installed is not the extras answer's to remove. The answer stays "" (the options
// page records nothing when the person only presses Next), and the boot retry applies it: Firefox must still be there.
#[test]
fn the_extras_answer_never_removes_the_browser_the_browser_choice_installed() {
    let e = Env::new("ensure-kept");
    assert!(e.run(&["ensure", "firefox"], false).status.success());
    assert_eq!(out(&e.run(&["status"], false)), "", "the empty answer is already in place");
    assert!(e.run(&["apply", ""], false).status.success());
    assert!(!e.log().contains("dnf remove"), "{}", e.log());
    let v: serde_json::Value = serde_json::from_str(&out(&e.run(&["list"], false))).unwrap();
    let ff = v["items"].as_array().unwrap().iter().find(|i| i["id"] == "firefox").unwrap();
    assert_eq!(ff["installed"], true, "{ff}");
}

// Ticked on the options page as well, the browser is the answer's: the status says so, and unticking it there removes it.
#[test]
fn a_browser_the_answer_names_belongs_to_the_answer() {
    let e = Env::new("ensure-then-answer");
    assert!(e.run(&["ensure", "firefox"], false).status.success());
    assert!(e.run(&["apply", "firefox"], false).status.success());
    assert_eq!(out(&e.run(&["status"], false)), "firefox");
    assert!(e.run(&["apply", ""], false).status.success());
    assert!(e.log().contains("dnf remove"), "{}", e.log());
}

// review N-812d: ensure keeps every installed option of its menu, also one whose post step failed (an NVIDIA driver whose akmods
// failed), instead of removing it
#[test]
fn ensure_keeps_an_option_whose_post_step_failed() {
    let e = Env::new("ensure-half");
    e.script("akmods", "exit 1\n");
    e.script("dracut", "exit 0\n");
    assert_eq!(e.run(&["apply", "nvidia"], false).status.code(), Some(1));
    assert!(e.run(&["ensure", "firefox"], false).status.success());
    assert!(!e.log().contains("dnf remove"), "{}", e.log());
}

/// N-901l, the throttled install: a dnf that fetches a little and then stalls. The progress file shows the download moving, then the person's
/// Cancel (a request file) stops the real process group, undoes the item, and the run ends cleanly without calling it a failure.
#[test]
fn a_stalled_download_shows_progress_and_a_cancel_stops_it_and_leaves_nothing_behind() {
    let e = Env::new("stall");
    e.script(
        "dnf",
        "echo \"dnf $*\" >> \"$NISSE_LOG\"\n\
         echo 'Total size of inbound packages is 53 MiB. Need to download 53 MiB.'\n\
         echo '[ 1/46] one-0:1.fc44.x86_64 100% |   1.0 MiB/s | 210.7 KiB |  00m00s'\n\
         sleep 120 &\nsleep 120\n",
    );
    let root = e.dir.join("root");
    let progress = root.join("var/lib/nisse/extras/progress.json");
    let cancel = root.join("run/nisse-extras/cancel");
    fs::create_dir_all(cancel.parent().unwrap()).unwrap();
    let started = std::time::Instant::now();
    let mut child = Command::new(env!("CARGO_BIN_EXE_nisse-extras"))
        .args(["apply", "chrome"])
        .env("NISSE_EXTRAS_DIR", Env::catalog())
        .env("NISSE_EXTRAS_ROOT", &root)
        .env("NISSE_EXTRAS_BIN", e.dir.join("bin"))
        .env("NISSE_LOG", e.dir.join("log"))
        .stdout(std::process::Stdio::null())
        .stderr(std::process::Stdio::null())
        .spawn()
        .unwrap();
    // wait until the page would see the download
    let mut seen = serde_json::Value::Null;
    for _ in 0..100 {
        if let Ok(text) = fs::read_to_string(&progress) {
            let p: serde_json::Value = serde_json::from_str(&text).unwrap_or(serde_json::Value::Null);
            if p["items"][0]["phase"] == "downloading" && p["items"][0]["done_bytes"].as_u64().unwrap_or(0) > 0 {
                seen = p;
                break;
            }
        }
        std::thread::sleep(std::time::Duration::from_millis(100));
    }
    assert_ne!(seen, serde_json::Value::Null, "the download shows in the progress file");
    assert_eq!(seen["items"][0]["total_bytes"], 53 * 1024 * 1024);
    assert_eq!(seen["items"][0]["state"], "working");
    fs::write(&cancel, "").unwrap();
    let status = child.wait().unwrap();
    assert!(status.success(), "a cancel is not a failure: {status:?}");
    assert!(started.elapsed() < std::time::Duration::from_secs(30), "the stalled dnf and its sleep were stopped, not waited for");
    let p: serde_json::Value = serde_json::from_str(&fs::read_to_string(&progress).unwrap()).unwrap();
    assert_eq!(p["items"][0]["state"], "cancelled");
    assert_eq!(p["finished"], true);
    assert!(!root.join("etc/yum.repos.d/nisse-extras-google.repo").exists(), "the repository this attempt made is gone");
    assert!(!cancel.exists());
    assert_eq!(out(&e.run(&["status"], false)), "", "not installed, so the answer is still unmet");
}
