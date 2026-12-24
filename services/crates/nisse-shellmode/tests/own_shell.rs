// SPDX-License-Identifier: GPL-2.0-or-later
// N-940g level 3: the person's own version of the desktop, and the ways back to the shipped one.
#![cfg(unix)]
use nisse_shellmode::own_shell::{first_error, OwnShell};
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;
use std::time::Duration;

struct Rig {
    dir: PathBuf,
    own: OwnShell,
}

fn rig(name: &str) -> Rig {
    let dir = std::env::temp_dir().join(format!("nisse-ownshell-{name}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    let shipped = dir.join("usr/org.nisse.columns");
    fs::create_dir_all(shipped.join("contents/ui")).unwrap();
    fs::write(shipped.join("metadata.json"), "{\"id\":\"org.nisse.columns\"}").unwrap();
    fs::write(shipped.join("contents/ui/main.qml"), "Shipped {}").unwrap();
    let script = |name: &str, body: &str| {
        let p = dir.join(name);
        fs::write(&p, format!("#!/bin/sh\necho \"$@\" >> '{}'\n{body}\n", dir.join("calls").display())).unwrap();
        fs::set_permissions(&p, fs::Permissions::from_mode(0o755)).unwrap();
        p.display().to_string()
    };
    let systemctl = script("systemctl", &format!("case \"$*\" in *is-active*) [ ! -e '{}' ] ;; esac", dir.join("down").display()));
    let journalctl = script("journalctl", &format!("cat '{}' 2>/dev/null", dir.join("journal").display()));
    let own = OwnShell { shipped, systemctl, journalctl, ..OwnShell::new(&dir.join("data")) };
    Rig { dir, own }
}

impl Rig {
    /// The AI made a change and it was put in place.
    fn change(&self, qml: &str) {
        let staged = self.dir.join("staged");
        let _ = fs::remove_dir_all(&staged);
        if self.own.section.is_dir() {
            fs::create_dir_all(staged.join("contents/ui")).unwrap();
            fs::copy(self.own.section.join("contents/ui/main.qml"), staged.join("contents/ui/main.qml")).unwrap();
        } else {
            fs::create_dir_all(&staged).unwrap();
        }
        self.own.seed(&staged).unwrap();
        fs::write(staged.join("contents/ui/main.qml"), qml).unwrap();
        let _ = fs::remove_dir_all(&self.own.section);
        fs::create_dir_all(self.own.section.parent().unwrap()).unwrap();
        fs::rename(&staged, &self.own.section).unwrap();
    }
    fn plasma_reads(&self) -> String {
        fs::read_to_string(self.own.installed.join("contents/ui/main.qml")).unwrap_or_default()
    }
}

#[test]
fn the_ai_starts_from_the_shipped_desktop_and_plasma_gets_the_change() {
    let r = rig("change");
    assert!(!r.own.sync().unwrap(), "with no version of their own nothing is put in Plasma's way");
    assert!(!r.own.installed.exists());
    r.change("Mine {}");
    assert!(r.own.section.join("metadata.json").is_file(), "the whole shipped package is there to change");
    fs::write(r.own.section.join("metadata.json"), "{\"id\":\"something.else\"}").unwrap();
    assert!(r.own.sync().unwrap());
    assert_eq!(r.plasma_reads(), "Mine {}");
    assert!(fs::read_to_string(r.own.installed.join("metadata.json")).unwrap().contains("org.nisse.columns"), "what the package is stays nisse's word");
}

#[test]
fn restore_brings_the_shipped_desktop_back_and_keeps_theirs() {
    let r = rig("restore");
    r.change("Mine {}");
    r.own.sync().unwrap();
    assert!(r.own.restore().unwrap());
    assert!(!r.own.installed.exists() && !r.own.section.exists());
    let saved = r.own.section.parent().unwrap().join(".saved/shell/contents/ui/main.qml");
    assert_eq!(fs::read_to_string(saved).unwrap(), "Mine {}");
    assert!(!r.own.restore().unwrap(), "twice does no harm");
}

#[test]
fn a_version_made_for_an_older_nisse_is_set_aside() {
    let r = rig("outdated");
    r.change("Mine {}");
    r.own.sync().unwrap();
    assert!(!r.own.set_aside_if_outdated(), "the same nisse: it stays");
    fs::write(r.own.shipped.join("contents/ui/main.qml"), "Shipped, newer {}").unwrap();
    assert!(r.own.set_aside_if_outdated());
    assert!(!r.own.installed.exists());
    assert!(r.own.section.is_dir(), "it is not thrown away");
}

#[test]
fn a_folder_that_is_not_ours_is_left_alone() {
    let r = rig("theirs");
    fs::create_dir_all(&r.own.installed).unwrap();
    fs::write(r.own.installed.join("metadata.json"), "hand made").unwrap();
    r.change("Mine {}");
    assert!(r.own.sync().is_err());
    assert_eq!(fs::read_to_string(r.own.installed.join("metadata.json")).unwrap(), "hand made");
}

#[test]
fn a_change_that_does_not_load_is_noticed() {
    let r = rig("watch");
    r.change("Mine {}");
    r.own.sync().unwrap();
    assert_eq!(r.own.restart_and_watch(Duration::ZERO), Ok(()));
    let calls = fs::read_to_string(r.dir.join("calls")).unwrap();
    assert!(calls.contains("--user restart plasma-plasmashell.service"), "through Plasma's own unit: {calls}");
    fs::write(r.dir.join("journal"), format!("qml: hello\nfile://{}/contents/ui/main.qml:12:5: Colums is not a type\n", r.own.installed.display())).unwrap();
    assert_eq!(r.own.restart_and_watch(Duration::from_secs(5)), Err("contents/ui/main.qml:12:5: Colums is not a type".into()));
    fs::remove_file(r.dir.join("journal")).unwrap();
    fs::write(r.dir.join("down"), "").unwrap();
    assert!(r.own.restart_and_watch(Duration::ZERO).unwrap_err().contains("stay up"));
}

#[test]
fn a_warning_is_not_an_error_and_neither_is_somebody_elses() {
    let here = "/home/sam/.local/share/plasma/plasmoids/org.nisse.columns";
    assert_eq!(first_error(&format!("file://{here}/contents/ui/main.qml:40: TypeError: Cannot read property 'x' of null"), here), None);
    assert_eq!(first_error("file:///usr/share/plasma/plasmoids/org.kde.clock/main.qml:3 Foo is not a type", here), None);
    assert!(first_error(&format!("error when loading applet \"org.nisse.columns\" QList(\"file://{here}/contents/ui/main.qml:3:1: Expected token `}}'\")"), here).is_some());
}
