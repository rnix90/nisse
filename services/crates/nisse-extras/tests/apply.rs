// SPDX-License-Identifier: GPL-2.0-or-later
//! N-507d: ticking an option installs it from its pinned repository, unticking removes it and what it left, and nothing else is touched.
use std::collections::BTreeSet;
use std::fs;
use std::path::PathBuf;

use nisse_extras::apply::{apply, apply_group, installed, reboot_needed, status, status_group, Paths, Runner};
use nisse_extras::catalog::Catalog;
use nisse_extras::live::{Event, Verdict};

const GOOD_FP: &str = "EB4C1BFD4F042F6DDDCCEC917721F63BD38B4796";

/// Records every command; a few are scripted. `curl` writes a key file, `gpg` answers with a fingerprint line.
struct Fake {
    log: Vec<Vec<String>>,
    fingerprint: String,
    failing: BTreeSet<String>,
    rpm_has: BTreeSet<String>,
    qa: Vec<String>,
    /// What the first `dnf install` shows its watcher before it runs (N-901l).
    script: Vec<Step>,
    /// Where the progress file is, to read it while a scripted command runs, and what it said after each step.
    progress_path: Option<PathBuf>,
    seen: Vec<serde_json::Value>,
}

enum Step {
    Line(&'static str),
    Tick(u64),
    Sleep(u64),
    /// The person pressed Cancel on the page: its request file appears.
    Cancel(PathBuf),
}

impl Fake {
    fn new() -> Fake {
        Fake {
            log: vec![],
            fingerprint: GOOD_FP.to_string(),
            failing: BTreeSet::new(),
            rpm_has: BTreeSet::new(),
            qa: vec![],
            script: vec![],
            progress_path: None,
            seen: vec![],
        }
    }
    fn ran(&self, needle: &[&str]) -> usize {
        self.log
            .iter()
            .filter(|c| needle.iter().all(|n| c.iter().any(|a| a == n)))
            .count()
    }
}

impl Runner for Fake {
    fn run_watched(&mut self, argv: &[String], watch: &mut dyn FnMut(Event) -> Verdict) -> Result<String, String> {
        if argv[0] == "dnf" && argv[1] == "install" && !self.script.is_empty() {
            for step in std::mem::take(&mut self.script) {
                let verdict = match step {
                    Step::Line(l) => watch(Event::Line(l)),
                    Step::Tick(a) => watch(Event::Tick { activity: a }),
                    Step::Sleep(ms) => {
                        std::thread::sleep(std::time::Duration::from_millis(ms));
                        Verdict::Continue
                    }
                    Step::Cancel(p) => {
                        fs::create_dir_all(p.parent().unwrap()).unwrap();
                        fs::write(p, "").unwrap();
                        Verdict::Continue
                    }
                };
                if let Some(path) = &self.progress_path {
                    if let Ok(text) = fs::read_to_string(path) {
                        self.seen.push(serde_json::from_str(&text).unwrap());
                    }
                }
                if verdict == Verdict::Cancel {
                    self.log.push(argv.to_vec());
                    return Err("dnf was cancelled".into());
                }
            }
        }
        self.run(argv)
    }

    fn run(&mut self, argv: &[String]) -> Result<String, String> {
        self.log.push(argv.to_vec());
        let joined = argv.join(" ");
        for f in &self.failing {
            if joined.contains(f.as_str()) {
                return Err(format!("{f} failed"));
            }
        }
        match argv[0].as_str() {
            "curl" => {
                let out = argv
                    .iter()
                    .position(|a| a == "-o")
                    .map(|i| argv[i + 1].clone())
                    .unwrap();
                fs::write(out, "-----BEGIN PGP PUBLIC KEY BLOCK-----\n").unwrap();
                Ok(String::new())
            }
            "gpg" => Ok(format!(
                "pub:-:4096:1:7721F63BD38B4796:1460000000:::-:::scESC::::::23::0:\nfpr:::::::::{}:\n",
                self.fingerprint
            )),
            "rpm" => {
                if argv[1] == "-qa" {
                    return Ok(self.qa.join(
                        "
",
                    ));
                }
                if self.rpm_has.contains(&argv[2]) {
                    Ok(argv[2].clone())
                } else {
                    Err("not installed".into())
                }
            }
            "dnf" => {
                // dnf5 refuses a bare "--" (N-306i, found on a real machine 2026-12-07): "Unknown argument "--" for command "install""
                if argv.iter().any(|a| a == "--") {
                    return Err("dnf failed (2): Unknown argument \"--\" for command \"install\".".into());
                }
                // what dnf did to the package database, so the next `rpm -q` tells the truth: the words after the verb that are not options
                let pkgs: Vec<String> = argv[2..].iter().filter(|a| !a.starts_with('-')).cloned().collect();
                if argv[1] == "install" && !argv.contains(&"--downloadonly".to_string()) {
                    self.rpm_has.extend(pkgs);
                } else if argv[1] == "remove" {
                    for p in &pkgs {
                        self.rpm_has.remove(p);
                    }
                }
                Ok(String::new())
            }
            _ => Ok(String::new()),
        }
    }
}

struct Env {
    cat: Catalog,
    paths: Paths,
}

fn env(name: &str) -> Env {
    let dir = std::env::temp_dir().join(format!("nisse-extras-apply-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    let cat_dir = dir.join("extras.d");
    for sub in ["items", "repos", "terms"] {
        fs::create_dir_all(cat_dir.join(sub)).unwrap();
    }
    let w = |p: &str, c: &str| fs::write(cat_dir.join(p), c).unwrap();
    w("repos/google.toml", &format!("id = \"google\"\nname = \"Google Chrome\"\nbaseurl = \"https://dl.example/chrome\"\nkey_url = \"https://dl.example/key.pub\"\nkey_fingerprint = \"{GOOD_FP}\"\n"));
    w("repos/fusion.toml", "id = \"fusion\"\nname = \"Fusion\"\nbaseurl = \"https://dl.example/fusion/$releasever\"\nkey_file = \"/usr/share/keys/fusion-$releasever\"\n");
    w("repos/lb.toml", "id = \"lb\"\nname = \"LB\"\nmetalink = \"https://dl.example/lb/metalink\"\nkey_url = \"https://dl.example/lb.gpg\"\nkey_fingerprint = \"1827C306E9944D99DF4CACF143B84301E4F68234\"\n");
    let item = |id: &str, order: u32, accept: bool, repos: &str, pkgs: &str, extra: &str| {
        w(
            &format!("items/{order}-{id}.toml"),
            &format!("id = \"{id}\"\ntitle = \"T {id}\"\nsummary = \"S {id}.\"\nsource = \"src\"\nlicense = \"lic\"\naccept = {accept}\norder = {order}\nrepos = {repos}\npackages = {pkgs}\n{extra}"),
        );
        w(&format!("terms/{id}.txt"), "terms\n");
    };
    item("chrome", 10, true, "[\"google\"]", "[\"google-chrome-stable\"]", "");
    item("fa", 20, false, "[\"fusion\"]", "[\"pkg-a\"]", "");
    item("s1", 70, false, "[\"fusion\"]", "[\"pkg-shared\"]", "");
    item("s2", 71, false, "[\"fusion\"]", "[\"pkg-shared\"]", "");
    item(
        "ba",
        110,
        false,
        "[\"fusion\"]",
        "[\"pkg-ba\"]",
        "group = \"boards\"\nremove_paths = [\"/opt/ba\", \"/usr/local/bin/ba-tool\"]\n",
    );
    item(
        "ff",
        25,
        false,
        "[\"fusion\"]",
        "[\"pkg-f\"]",
        "[[files]]\npath = \"/etc/default/ff\"\ncontents = \"mode=off\\n\"\n",
    );
    item(
        "fb",
        30,
        true,
        "[\"fusion\"]",
        "[\"pkg-b\", \"pkg-c\"]",
        "post = [[\"akmods\", \"--force\"]]\nreboot = true\nremove_also = [\"kmod-fb*\"]\n",
    );
    item(
        "swap",
        40,
        false,
        "[\"lb\"]",
        "[\"Sunshine\"]",
        "replaces = [\"sunshine\"]\n",
    );
    Env {
        cat: Catalog::load(&cat_dir).unwrap(),
        paths: Paths::new(PathBuf::from(&dir)),
    }
}

fn want(ids: &[&str]) -> Vec<String> {
    ids.iter().map(|s| s.to_string()).collect()
}

fn repo_file(e: &Env, id: &str) -> PathBuf {
    e.paths.repo_file(id)
}

#[test]
fn ticking_chrome_fetches_checks_and_pins_the_key_then_installs() {
    let e = env("chrome");
    let mut f = Fake::new();
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["chrome"])).unwrap();
    assert!(out.failed.is_empty(), "{:?}", out.failed);
    assert_eq!(f.ran(&["curl", "https://dl.example/key.pub"]), 1);
    assert_eq!(f.ran(&["gpg", "--show-keys", "--with-colons"]), 1);
    assert_eq!(f.ran(&["dnf", "install", "-y", "google-chrome-stable"]), 1);
    let repo = fs::read_to_string(repo_file(&e, "google")).unwrap();
    assert!(repo.contains("[nisse-extras-google]"));
    assert!(repo.contains("baseurl=https://dl.example/chrome"));
    assert!(repo.contains("gpgcheck=1"));
    assert!(repo.contains("gpgkey=file:///etc/pki/rpm-gpg/nisse-extras-google"));
    assert!(e.paths.key_file("google").exists());
    assert_eq!(installed(&e.paths), vec!["chrome"]);
}

#[test]
fn a_key_with_the_wrong_fingerprint_is_refused_and_nothing_installs() {
    let e = env("badfp");
    let mut f = Fake::new();
    f.fingerprint = "0000000000000000000000000000000000000000".into();
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["chrome"])).unwrap();
    assert_eq!(out.failed.len(), 1);
    assert!(out.failed[0].1.contains("fingerprint"), "{:?}", out.failed);
    assert_eq!(f.ran(&["dnf", "install"]), 0);
    assert!(!repo_file(&e, "google").exists());
    assert!(
        !e.paths.key_file("google").exists(),
        "a key that failed the check must not stay on disk"
    );
    assert!(installed(&e.paths).is_empty());
}

#[test]
fn a_repo_with_a_shipped_key_file_downloads_nothing() {
    let e = env("keyfile");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["fa"])).unwrap();
    // the only curl is the look at the network; no key is fetched
    assert_eq!(f.ran(&["curl"]), 1);
    assert_eq!(f.ran(&["curl", "-fsI"]), 1);
    let repo = fs::read_to_string(repo_file(&e, "fusion")).unwrap();
    assert!(
        repo.contains("gpgkey=file:///usr/share/keys/fusion-$releasever"),
        "{repo}"
    );
    assert!(repo.contains("baseurl=https://dl.example/fusion/$releasever"));
}

#[test]
fn a_metalink_repo_writes_a_metalink_line() {
    let e = env("metalink");
    let mut f = Fake::new();
    f.fingerprint = "1827C306E9944D99DF4CACF143B84301E4F68234".into();
    apply(&e.cat, &e.paths, &mut f, &want(&["swap"])).unwrap();
    let repo = fs::read_to_string(repo_file(&e, "lb")).unwrap();
    assert!(repo.contains("metalink=https://dl.example/lb/metalink"));
    assert!(!repo.contains("baseurl="));
}

#[test]
fn an_item_already_installed_runs_nothing() {
    let e = env("again");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["fa"])).unwrap();
    let before = f.log.len();
    apply(&e.cat, &e.paths, &mut f, &want(&["fa"])).unwrap();
    assert_eq!(f.log.len(), before);
}

#[test]
fn an_unknown_id_is_refused_before_any_command_runs() {
    let e = env("unknown");
    let mut f = Fake::new();
    let err = apply(&e.cat, &e.paths, &mut f, &want(&["fa", "nope"])).unwrap_err();
    assert!(err.contains("nope"), "{err}");
    assert!(f.log.is_empty());
}

#[test]
fn unticking_removes_the_packages_and_the_repo_it_wrote() {
    let e = env("untick");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["chrome"])).unwrap();
    let out = apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert!(out.failed.is_empty());
    assert_eq!(f.ran(&["dnf", "remove", "-y", "google-chrome-stable"]), 1);
    assert!(!repo_file(&e, "google").exists());
    assert!(!e.paths.key_file("google").exists());
    assert!(installed(&e.paths).is_empty());
}

#[test]
fn a_repo_two_items_use_stays_until_the_last_one_goes() {
    let e = env("shared");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["fa", "fb"])).unwrap();
    apply(&e.cat, &e.paths, &mut f, &want(&["fb"])).unwrap();
    assert!(repo_file(&e, "fusion").exists(), "fb still uses it");
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert!(!repo_file(&e, "fusion").exists());
}

#[test]
fn only_what_the_item_lists_is_removed() {
    let e = env("only");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["fb"])).unwrap();
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    let remove = f
        .log
        .iter()
        .find(|c| c[0] == "dnf" && c.contains(&"remove".to_string()))
        .unwrap();
    assert_eq!(&remove[remove.len() - 2..], ["pkg-b", "pkg-c"]);
}

#[test]
fn a_failed_install_leaves_no_repo_behind_and_is_reported() {
    let e = env("fail");
    let mut f = Fake::new();
    f.failing.insert("install -y pkg-a".into());
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["fa"])).unwrap();
    assert_eq!(out.failed.len(), 1);
    assert_eq!(out.failed[0].0, "fa");
    assert!(!repo_file(&e, "fusion").exists());
    assert!(installed(&e.paths).is_empty());
}

#[test]
fn a_failure_in_one_item_does_not_stop_the_others() {
    let e = env("others");
    let mut f = Fake::new();
    f.failing.insert("install -y pkg-a".into());
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["fa", "chrome"])).unwrap();
    assert_eq!(out.failed.len(), 1);
    assert_eq!(installed(&e.paths), vec!["chrome"]);
}

#[test]
fn a_replacing_item_removes_what_it_replaces_first_and_puts_it_back_on_untick() {
    let e = env("swap");
    let mut f = Fake::new();
    f.fingerprint = "1827C306E9944D99DF4CACF143B84301E4F68234".into();
    f.rpm_has.insert("sunshine".into());
    apply(&e.cat, &e.paths, &mut f, &want(&["swap"])).unwrap();
    let remove = f
        .log
        .iter()
        .position(|c| c.join(" ") == "dnf remove -y --setopt=clean_requirements_on_remove=true sunshine")
        .expect("removes the clean build");
    let install = f
        .log
        .iter()
        .position(|c| c.join(" ") == "dnf install -y Sunshine")
        .expect("installs the full build");
    assert!(remove < install);
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert_eq!(
        f.log.last().unwrap().join(" "),
        "dnf install -y sunshine",
        "the clean build comes back"
    );
}

#[test]
fn a_replacing_item_that_fails_puts_the_replaced_package_back() {
    let e = env("swapfail");
    let mut f = Fake::new();
    f.fingerprint = "1827C306E9944D99DF4CACF143B84301E4F68234".into();
    f.rpm_has.insert("sunshine".into());
    f.failing.insert("install -y Sunshine".into());
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["swap"])).unwrap();
    assert_eq!(out.failed.len(), 1);
    assert_eq!(f.log.last().unwrap().join(" "), "dnf install -y sunshine");
}

#[test]
fn nothing_is_removed_or_restored_when_the_replaced_package_was_not_installed() {
    let e = env("swapnone");
    let mut f = Fake::new();
    f.fingerprint = "1827C306E9944D99DF4CACF143B84301E4F68234".into();
    apply(&e.cat, &e.paths, &mut f, &want(&["swap"])).unwrap();
    assert_eq!(f.ran(&["dnf", "remove"]), 0);
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert_eq!(
        f.ran(&["dnf", "install", "sunshine"]),
        0,
        "it was never there, so it is not put back"
    );
}

#[test]
fn post_commands_run_after_the_install_and_a_reboot_is_asked_for() {
    let e = env("post");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["fb"])).unwrap();
    let install = f
        .log
        .iter()
        .position(|c| c[0] == "dnf" && c.contains(&"pkg-b".to_string()))
        .unwrap();
    let post = f.log.iter().position(|c| c[0] == "akmods").unwrap();
    assert!(install < post);
    assert!(reboot_needed(&e.paths));
}

#[test]
fn a_failed_post_command_fails_the_item() {
    let e = env("postfail");
    let mut f = Fake::new();
    f.failing.insert("akmods".into());
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["fb"])).unwrap();
    assert_eq!(out.failed.len(), 1);
    assert!(!reboot_needed(&e.paths));
}

#[test]
fn status_lists_the_installed_in_catalog_order() {
    let e = env("status");
    let mut f = Fake::new();
    assert_eq!(status(&e.cat, &e.paths), "");
    apply(&e.cat, &e.paths, &mut f, &want(&["fb", "chrome"])).unwrap();
    assert_eq!(status(&e.cat, &e.paths), "chrome,fb");
}

#[test]
fn progress_says_what_is_waiting_working_done_or_failed() {
    let e = env("progress");
    let mut f = Fake::new();
    f.failing.insert("install -y pkg-a".into());
    apply(&e.cat, &e.paths, &mut f, &want(&["fa", "chrome"])).unwrap();
    let p: serde_json::Value = serde_json::from_str(&fs::read_to_string(e.paths.progress_file()).unwrap()).unwrap();
    assert_eq!(p["finished"], true);
    let states: Vec<(String, String)> = p["items"]
        .as_array()
        .unwrap()
        .iter()
        .map(|i| (i["id"].as_str().unwrap().into(), i["state"].as_str().unwrap().into()))
        .collect();
    assert_eq!(
        states,
        [
            ("chrome".to_string(), "done".to_string()),
            ("fa".to_string(), "failed".to_string())
        ]
    );
}

#[test]
fn a_package_that_was_already_installed_is_not_removed_on_untick() {
    let e = env("preinstalled");
    let mut f = Fake::new();
    f.rpm_has.insert("pkg-b".into());
    apply(&e.cat, &e.paths, &mut f, &want(&["fb"])).unwrap();
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    let remove = f
        .log
        .iter()
        .find(|c| c[0] == "dnf" && c.contains(&"remove".to_string()))
        .unwrap();
    assert!(
        !remove.contains(&"pkg-b".to_string()),
        "pkg-b was there before nisse, so it stays: {remove:?}"
    );
    assert!(remove.contains(&"pkg-c".to_string()));
}

#[test]
fn nothing_is_removed_when_every_package_was_already_there() {
    let e = env("allthere");
    let mut f = Fake::new();
    f.rpm_has.insert("pkg-a".into());
    apply(&e.cat, &e.paths, &mut f, &want(&["fa"])).unwrap();
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert_eq!(f.ran(&["dnf", "remove"]), 0);
    assert!(installed(&e.paths).is_empty());
}

#[test]
fn with_no_prefix_the_files_are_under_the_real_root_not_the_current_folder() {
    // the live check in the build VM caught this: an empty prefix made every path relative
    for paths in [Paths::new(PathBuf::new()), Paths::new(PathBuf::from("/"))] {
        assert_eq!(
            paths.repo_file("x"),
            PathBuf::from("/etc/yum.repos.d/nisse-extras-x.repo")
        );
        assert_eq!(paths.key_file("x"), PathBuf::from("/etc/pki/rpm-gpg/nisse-extras-x"));
        assert_eq!(paths.state_file(), PathBuf::from("/var/lib/nisse/extras/state.json"));
        assert_eq!(
            paths.progress_file(),
            PathBuf::from("/var/lib/nisse/extras/progress.json")
        );
    }
}

fn real(e: &Env, path: &str) -> PathBuf {
    e.paths.under_root(path)
}

#[test]
fn a_preseeded_file_exists_when_dnf_runs_and_is_removed_on_untick() {
    let e = env("preseed");
    let target = real(&e, "/etc/default/ff");
    let seen = std::rc::Rc::new(std::cell::Cell::new(false));
    struct Spy {
        inner: Fake,
        target: PathBuf,
        seen: std::rc::Rc<std::cell::Cell<bool>>,
    }
    impl Runner for Spy {
        fn run(&mut self, argv: &[String]) -> Result<String, String> {
            if argv[0] == "dnf" && argv.contains(&"install".to_string()) {
                self.seen.set(self.target.exists());
            }
            self.inner.run(argv)
        }
    }
    let mut spy = Spy {
        inner: Fake::new(),
        target: target.clone(),
        seen: seen.clone(),
    };
    apply(&e.cat, &e.paths, &mut spy, &want(&["ff"])).unwrap();
    assert!(
        seen.get(),
        "the file must be there before the package's own scripts run"
    );
    assert_eq!(fs::read_to_string(&target).unwrap(), "mode=off\n");
    apply(&e.cat, &e.paths, &mut spy, &want(&[])).unwrap();
    assert!(!target.exists());
}

#[test]
fn a_file_that_was_already_there_is_left_alone() {
    let e = env("preseed-existing");
    let target = real(&e, "/etc/default/ff");
    fs::create_dir_all(target.parent().unwrap()).unwrap();
    fs::write(&target, "mine\n").unwrap();
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["ff"])).unwrap();
    assert_eq!(fs::read_to_string(&target).unwrap(), "mine\n");
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert_eq!(
        fs::read_to_string(&target).unwrap(),
        "mine\n",
        "it was not nisse's to remove"
    );
}

#[test]
fn a_preseeded_file_is_removed_when_the_install_fails() {
    let e = env("preseed-fail");
    let mut f = Fake::new();
    f.failing.insert("install -y pkg-f".into());
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["ff"])).unwrap();
    assert_eq!(out.failed.len(), 1);
    assert!(!real(&e, "/etc/default/ff").exists());
}

#[test]
fn a_replacing_item_downloads_first_and_touches_nothing_when_that_fails() {
    let e = env("dryrun");
    let mut f = Fake::new();
    f.fingerprint = "1827C306E9944D99DF4CACF143B84301E4F68234".into();
    f.rpm_has.insert("sunshine".into());
    f.failing.insert("--downloadonly".into());
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["swap"])).unwrap();
    assert_eq!(out.failed.len(), 1);
    assert_eq!(
        f.ran(&["dnf", "remove"]),
        0,
        "the clean sunshine must stay when the replacement cannot be had"
    );
    assert!(!repo_file(&e, "lb").exists());
}

#[test]
fn a_replacing_item_downloads_before_it_removes() {
    let e = env("dlfirst");
    let mut f = Fake::new();
    f.fingerprint = "1827C306E9944D99DF4CACF143B84301E4F68234".into();
    f.rpm_has.insert("sunshine".into());
    apply(&e.cat, &e.paths, &mut f, &want(&["swap"])).unwrap();
    let dl = f
        .log
        .iter()
        .position(|c| c.contains(&"--downloadonly".to_string()))
        .expect("a download-only run");
    let rm = f
        .log
        .iter()
        .position(|c| c.join(" ") == "dnf remove -y --setopt=clean_requirements_on_remove=true sunshine")
        .unwrap();
    assert!(dl < rm);
}

#[test]
fn packages_a_post_command_built_are_removed_with_the_item() {
    // akmods builds kmod-nvidia-<kernel> on the machine; dnf never installed it, so only a pattern can find it
    let e = env("alsoremove");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["fb"])).unwrap();
    f.qa = vec!["kmod-fb-6.19.10".into()];
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    let remove = f
        .log
        .iter()
        .find(|c| c[0] == "dnf" && c.contains(&"remove".to_string()))
        .unwrap();
    assert!(remove.contains(&"kmod-fb-6.19.10".to_string()), "{remove:?}");
    assert!(f
        .log
        .iter()
        .any(|c| c[0] == "rpm" && c[1] == "-qa" && c.contains(&"kmod-fb*".to_string())));
}

#[test]
fn without_a_network_nothing_is_tried_and_every_item_says_so() {
    // an install on a machine that is offline must not sit in dnf's long timeouts: the setup window would hang, and at boot the login screen would wait
    let e = env("offline");
    let mut f = Fake::new();
    f.failing.insert("fedoraproject.org".into());
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["fa", "chrome"])).unwrap();
    assert_eq!(out.failed.len(), 2);
    assert!(
        out.failed.iter().all(|(_, why)| why.contains("network")),
        "{:?}",
        out.failed
    );
    assert_eq!(f.ran(&["dnf"]), 0);
    assert!(!repo_file(&e, "fusion").exists() && !repo_file(&e, "google").exists());
    assert!(installed(&e.paths).is_empty());
    assert_eq!(
        status(&e.cat, &e.paths),
        "",
        "the answer stays unmet, so the next start tries again"
    );
}

#[test]
fn removing_needs_no_network() {
    let e = env("offline-remove");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["fa"])).unwrap();
    f.failing.insert("fedoraproject.org".into());
    let out = apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert!(out.failed.is_empty(), "{:?}", out.failed);
    assert!(installed(&e.paths).is_empty());
}

#[test]
fn a_group_is_applied_on_its_own_and_leaves_the_others_alone() {
    let e = env("groups");
    let mut f = Fake::new();
    apply_group(&e.cat, &e.paths, &mut f, &want(&["fa"]), "extras").unwrap();
    // applying the boards group with nothing ticked must not remove the extras item
    apply_group(&e.cat, &e.paths, &mut f, &want(&["ba"]), "boards").unwrap();
    assert_eq!(installed(&e.paths), vec!["ba", "fa"]);
    apply_group(&e.cat, &e.paths, &mut f, &want(&[]), "boards").unwrap();
    assert_eq!(installed(&e.paths), vec!["fa"], "only the boards item went");
    // and the other way round
    apply_group(&e.cat, &e.paths, &mut f, &want(&["ba"]), "boards").unwrap();
    apply_group(&e.cat, &e.paths, &mut f, &want(&[]), "extras").unwrap();
    assert_eq!(installed(&e.paths), vec!["ba"]);
}

#[test]
fn an_id_from_another_group_is_refused() {
    let e = env("othergroup");
    let mut f = Fake::new();
    let err = apply_group(&e.cat, &e.paths, &mut f, &want(&["ba"]), "extras").unwrap_err();
    assert!(err.contains("ba"), "{err}");
    let err = apply_group(&e.cat, &e.paths, &mut f, &want(&["fa"]), "boards").unwrap_err();
    assert!(err.contains("fa"), "{err}");
    assert!(f.log.is_empty());
}

#[test]
fn the_plain_apply_is_the_extras_group() {
    let e = env("plain");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["fa"])).unwrap();
    assert!(apply(&e.cat, &e.paths, &mut f, &want(&["ba"])).is_err());
}

#[test]
fn status_is_per_group() {
    let e = env("statusgroup");
    let mut f = Fake::new();
    apply_group(&e.cat, &e.paths, &mut f, &want(&["fa"]), "extras").unwrap();
    apply_group(&e.cat, &e.paths, &mut f, &want(&["ba"]), "boards").unwrap();
    assert_eq!(status_group(&e.cat, &e.paths, "extras"), "fa");
    assert_eq!(status_group(&e.cat, &e.paths, "boards"), "ba");
    assert_eq!(status(&e.cat, &e.paths), "fa");
}

#[test]
fn paths_an_item_fetched_are_removed_with_it() {
    let e = env("removepaths");
    let mut f = Fake::new();
    apply_group(&e.cat, &e.paths, &mut f, &want(&["ba"]), "boards").unwrap();
    let dir = e.paths.under_root("/opt/ba");
    // the post command of a real item makes this; the fake does not
    fs::create_dir_all(dir.join("sub")).unwrap();
    fs::write(dir.join("sub/file"), "x").unwrap();
    let tool = e.paths.under_root("/usr/local/bin/ba-tool");
    fs::create_dir_all(tool.parent().unwrap()).unwrap();
    fs::write(&tool, "x").unwrap();
    apply_group(&e.cat, &e.paths, &mut f, &want(&[]), "boards").unwrap();
    assert!(!dir.exists(), "the folder the item fetched is gone");
    assert!(!tool.exists(), "so is the file");
}

#[test]
fn removing_the_paths_of_an_item_that_never_made_them_is_fine() {
    let e = env("nopaths");
    let mut f = Fake::new();
    apply_group(&e.cat, &e.paths, &mut f, &want(&["ba"]), "boards").unwrap();
    let out = apply_group(&e.cat, &e.paths, &mut f, &want(&[]), "boards").unwrap();
    assert!(out.failed.is_empty(), "{:?}", out.failed);
}

fn removes_of(f: &Fake, pkg: &str) -> usize {
    f.log
        .iter()
        .filter(|c| c[0] == "dnf" && c.contains(&"remove".to_string()) && c.contains(&pkg.to_string()))
        .count()
}

#[test]
fn a_package_two_installed_items_share_stays_until_the_last_of_them_goes() {
    let e = env("shared-pkg");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["s1", "s2"])).unwrap();
    // s1 installed it (it was not there), s2 found it there
    apply(&e.cat, &e.paths, &mut f, &want(&["s2"])).unwrap();
    assert_eq!(removes_of(&f, "pkg-shared"), 0, "s2 still wants it");
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert_eq!(removes_of(&f, "pkg-shared"), 1, "it goes with the last item that wanted it");
}

#[test]
fn the_same_when_the_item_that_did_not_install_it_goes_first() {
    let e = env("shared-pkg2");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["s1", "s2"])).unwrap();
    apply(&e.cat, &e.paths, &mut f, &want(&["s1"])).unwrap();
    assert_eq!(removes_of(&f, "pkg-shared"), 0);
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert_eq!(removes_of(&f, "pkg-shared"), 1);
}

#[test]
fn a_shared_package_that_was_there_before_nisse_is_never_removed() {
    let e = env("shared-pkg3");
    let mut f = Fake::new();
    f.rpm_has.insert("pkg-shared".into());
    apply(&e.cat, &e.paths, &mut f, &want(&["s1", "s2"])).unwrap();
    apply(&e.cat, &e.paths, &mut f, &want(&[])).unwrap();
    assert_eq!(removes_of(&f, "pkg-shared"), 0);
}

#[test]
fn the_package_names_follow_the_options_with_no_dashes_dnf5_would_refuse() {
    // N-306i: dnf5 refuses "--"; a name that could act as an option is refused by the catalog instead (tests/catalog.rs)
    let e = env("dashdash");
    let mut f = Fake::new();
    apply(&e.cat, &e.paths, &mut f, &want(&["fa"])).unwrap();
    let install = f.log.iter().find(|c| c[0] == "dnf").unwrap();
    assert_eq!(install.join(" "), "dnf install -y pkg-a");
}

// ---- N-901l: progress, a stall, and cancel

const DNF_RUN: [&str; 6] = [
    "Total size of inbound packages is 17 KiB. Need to download 17 KiB.",
    "[1/1] google-chrome-stable-0:1.fc44.x86_64 100% |  38.2 KiB/s |  16.5 KiB |  00m00s",
    "Running transaction",
    "[1/3] Verify package files              100% | 250.0   B/s |   1.0   B |  00m00s",
    "[2/3] Prepare transaction               100% |   4.0   B/s |   1.0   B |  00m00s",
    "[3/3] Installing google-chrome-stable-0 100% |  49.0 KiB/s |  22.7 KiB |  00m00s",
];

fn item_of<'a>(p: &'a serde_json::Value, id: &str) -> &'a serde_json::Value {
    p["items"].as_array().unwrap().iter().find(|i| i["id"] == id).unwrap_or_else(|| panic!("no item {id} in {p}"))
}

#[test]
fn progress_tells_the_phase_the_amounts_and_the_time_while_an_item_installs() {
    let e = env("live");
    let mut f = Fake::new();
    f.progress_path = Some(e.paths.progress_file());
    f.script = DNF_RUN.iter().map(|l| Step::Line(l)).collect();
    apply(&e.cat, &e.paths, &mut f, &want(&["chrome"])).unwrap();
    let during: Vec<&serde_json::Value> = f.seen.iter().map(|p| item_of(p, "chrome")).collect();
    // after the totals line: downloading, with the amount to fetch
    assert_eq!(during[0]["phase"], "downloading");
    assert_eq!(during[0]["total_bytes"], 17 * 1024);
    assert_eq!(during[0]["done_bytes"], 0);
    // after the package line: all of it fetched
    assert_eq!(during[1]["done_bytes"], 16896);
    assert_eq!(during[1]["step"], serde_json::json!([1, 1]));
    // then installing, with its step
    assert_eq!(during[2]["phase"], "installing");
    assert_eq!(during[5]["step"], serde_json::json!([3, 3]));
    assert!(during[0]["started"].as_u64().unwrap() > 1_700_000_000, "unix seconds: {}", during[0]["started"]);
    assert!(during[0]["moved"].as_u64().unwrap() >= during[0]["started"].as_u64().unwrap());
    assert_eq!(during[0]["state"], "working");
    // the finished item says so, and keeps what it fetched
    let p: serde_json::Value = serde_json::from_str(&fs::read_to_string(e.paths.progress_file()).unwrap()).unwrap();
    let done = item_of(&p, "chrome");
    assert_eq!(done["state"], "done");
    assert_eq!(done["phase"], "done");
    assert_eq!(done["done_bytes"], 16896);
    // an item that was only waiting has no times and no amounts
    let waiting = {
        let e2 = env("live-waiting");
        let mut f2 = Fake::new();
        f2.progress_path = Some(e2.paths.progress_file());
        f2.script = vec![Step::Tick(0)];
        apply(&e2.cat, &e2.paths, &mut f2, &want(&["chrome", "fa"])).unwrap();
        f2.seen[0].clone()
    };
    let w = item_of(&waiting, "fa");
    assert_eq!((w["state"].as_str(), w["phase"].as_str(), w["started"].as_u64()), (Some("waiting"), Some("waiting"), Some(0)));
    assert!(w.get("total_bytes").is_none());
}

#[test]
fn it_says_when_it_last_moved_so_a_stall_shows() {
    let e = env("stall");
    let mut f = Fake::new();
    f.progress_path = Some(e.paths.progress_file());
    f.script = vec![
        Step::Tick(1_000_000),
        Step::Sleep(1100),
        Step::Tick(1_000_000), // nothing read or written for a second: not moving
        Step::Sleep(1100),
        Step::Tick(1_000_000 + 50_000), // it moved
        Step::Tick(1_000_000 + 50_000),
    ];
    apply(&e.cat, &e.paths, &mut f, &want(&["chrome"])).unwrap();
    let at = |i: usize| item_of(&f.seen[i], "chrome").clone();
    let started = at(0)["started"].as_u64().unwrap();
    assert_eq!(at(2)["moved"].as_u64().unwrap(), at(0)["moved"].as_u64().unwrap(), "a quiet second leaves `moved` where it was");
    assert!(at(4)["moved"].as_u64().unwrap() > at(2)["moved"].as_u64().unwrap(), "50 KB of I/O is movement");
    assert!(at(4)["moved"].as_u64().unwrap() >= started + 2);
}

#[test]
fn cancel_stops_this_item_undoes_it_and_goes_on_with_the_next() {
    let e = env("cancel");
    let mut f = Fake::new();
    f.progress_path = Some(e.paths.progress_file());
    // the person presses Cancel while chrome (the first item) installs; the next tick sees the request
    f.script = vec![Step::Line(DNF_RUN[0]), Step::Cancel(e.paths.cancel_file()), Step::Tick(5)];
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["chrome", "fa"])).unwrap();
    assert_eq!(out.cancelled, vec!["chrome".to_string()]);
    assert!(out.failed.is_empty(), "a cancel is not a failure: {:?}", out.failed);
    let p: serde_json::Value = serde_json::from_str(&fs::read_to_string(e.paths.progress_file()).unwrap()).unwrap();
    assert_eq!(item_of(&p, "chrome")["state"], "cancelled");
    assert_eq!(item_of(&p, "fa")["state"], "done", "the rest goes on");
    assert_eq!(p["finished"], true);
    // undone as a failure is: no repository, no key, nothing recorded as installed
    assert!(!repo_file(&e, "google").exists(), "the repository file this attempt made is gone");
    assert!(!e.paths.key_file("google").exists());
    assert!(!installed(&e.paths).contains(&"chrome".to_string()));
    assert!(installed(&e.paths).contains(&"fa".to_string()));
    assert!(!e.paths.cancel_file().exists(), "the request is used up, or it would cancel the next item too");
}

#[test]
fn an_old_cancel_request_does_not_cancel_a_new_install() {
    let e = env("stale-cancel");
    fs::create_dir_all(e.paths.cancel_file().parent().unwrap()).unwrap();
    fs::write(e.paths.cancel_file(), "").unwrap();
    let mut f = Fake::new();
    f.script = vec![Step::Tick(5)];
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["chrome"])).unwrap();
    assert!(out.cancelled.is_empty() && out.failed.is_empty());
    assert!(installed(&e.paths).contains(&"chrome".to_string()));
}

#[test]
fn a_cancel_while_the_packages_are_going_in_is_ignored_because_stopping_rpm_there_is_not_safe() {
    let e = env("cancel-installing");
    let mut f = Fake::new();
    f.script = vec![Step::Line(DNF_RUN[0]), Step::Line(DNF_RUN[2]), Step::Cancel(e.paths.cancel_file()), Step::Tick(5)];
    let out = apply(&e.cat, &e.paths, &mut f, &want(&["chrome"])).unwrap();
    assert!(out.cancelled.is_empty() && out.failed.is_empty());
    assert!(installed(&e.paths).contains(&"chrome".to_string()));
    assert!(!e.paths.cancel_file().exists(), "the request is dropped, not kept for the next item");
}

#[test]
fn the_last_lines_it_printed_are_kept_for_the_page_to_show() {
    let e = env("log");
    let mut f = Fake::new();
    f.progress_path = Some(e.paths.progress_file());
    f.script = (0..30).map(|_| Step::Line("Updating and loading repositories:")).collect();
    apply(&e.cat, &e.paths, &mut f, &want(&["chrome"])).unwrap();
    let last = item_of(f.seen.last().unwrap(), "chrome");
    assert_eq!(last["log"].as_array().unwrap().len(), 20, "only the newest twenty");
}
