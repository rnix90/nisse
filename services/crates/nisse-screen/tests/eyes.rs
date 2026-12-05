// SPDX-License-Identifier: GPL-2.0-or-later
//! The command outputs here are what an installed nisse printed on its setup and login screens.
use std::cell::RefCell;
use std::io;
use std::path::{Path, PathBuf};

use nisse_screen::eyes::*;
use nisse_screen::frame::{png_encode, Frame};
use nisse_screen::keymap::KeyTable;
use nisse_screen::policy::{Screen, ScreenKind};

fn me() -> u32 {
    // SAFETY: always succeeds.
    unsafe { libc::geteuid() }
}

fn temp(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-eyes-{name}-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir).unwrap();
    dir
}

/// Answers by what the command contains; `spectacle` runs `shot` on the output path.
struct Fake {
    answers: Vec<(&'static str, i32, String)>,
    shot: fn(&Path),
    ran: RefCell<Vec<Cmd>>,
    raw: Result<Frame, String>,
}

impl Fake {
    fn new() -> Fake {
        Fake {
            answers: vec![],
            shot: |_| {},
            ran: RefCell::new(vec![]),
            raw: Err("no card".into()),
        }
    }

    fn answer(mut self, has: &'static str, stdout: &str) -> Fake {
        self.answers.push((has, 0, stdout.into()));
        self
    }

    fn fail(mut self, has: &'static str, code: i32) -> Fake {
        self.answers.push((has, code, String::new()));
        self
    }
}

impl System for Fake {
    fn run(&self, cmd: &Cmd) -> io::Result<Output> {
        self.ran.borrow_mut().push(cmd.clone());
        let line = cmd.argv.join(" ");
        let found = self.answers.iter().find(|(has, ..)| line.contains(has));
        if line.contains("spectacle") && found.is_none() {
            (self.shot)(Path::new(cmd.argv.last().unwrap()));
            return Ok(Output {
                code: 0,
                stdout: String::new(),
            });
        }
        let (_, code, stdout) = found.ok_or_else(|| io::Error::other(format!("unexpected: {line}")))?;
        Ok(Output {
            code: *code,
            stdout: stdout.clone(),
        })
    }

    fn account(&self, uid: u32) -> Option<Account> {
        Some(Account {
            uid,
            gid: uid,
            name: "someone".into(),
            home: "/home/someone".into(),
        })
    }

    fn raw_capture(&self) -> Result<Frame, String> {
        self.raw.clone()
    }
}

fn seat(id: &str, session: &str) -> Fake {
    Fake::new()
        .answer("show-seat", &format!("{id}\n"))
        .answer("show-session", session)
}

fn screen(uid: u32) -> Screen {
    Screen {
        uid,
        kind: ScreenKind::Person,
        session: "1".into(),
        user: "someone".into(),
    }
}

fn grey() -> Frame {
    Frame {
        w: 4,
        h: 2,
        rgb: vec![90; 24],
    }
}

#[test]
fn the_active_session_of_the_seat_says_what_is_showing() {
    let setup = seat("1", "User=978\nName=nisse-setup\nClass=user\n");
    let found = active_screen(&setup).unwrap();
    assert_eq!(
        (found.uid, found.kind, found.session.as_str()),
        (978, ScreenKind::Setup, "1")
    );

    let login = seat("c1", "User=981\nName=plasmalogin\nClass=greeter\n");
    let found = active_screen(&login).unwrap();
    assert_eq!(
        (found.uid, found.kind, found.user.as_str()),
        (981, ScreenKind::Login, "plasmalogin")
    );
    // The question is about the seat's active session, not about whichever compositor is found first.
    assert!(login.ran.borrow()[1].argv.contains(&"c1".to_string()));

    let person = seat("3", "User=1000\nName=tester\nClass=user\n");
    assert_eq!(active_screen(&person).unwrap().kind, ScreenKind::Person);
}

#[test]
fn no_active_session_is_an_error() {
    let empty = Fake::new().answer("show-seat", "\n");
    assert!(active_screen(&empty).is_err());
}

#[test]
fn the_keys_come_from_the_compositors_keymap_for_the_layout_in_use() {
    let dvorak = KeyTable::from_names("us", "dvorak").unwrap();
    let system = Fake::new()
        .answer("getLayout", r#"{"type":"u","data":[1]}"#)
        .answer("key-table", &dvorak.to_json());
    assert_eq!(live_keys(&system, &screen(981)).unwrap(), dvorak);
    // asked of the screen's owner, in their session, for the layout in use
    let asked = system.ran.borrow()[1].clone();
    assert_eq!(asked.as_uid, Some(981));
    assert_eq!(
        asked.argv[asked.argv.len() - 3..],
        ["/usr/bin/nisse-screen", "key-table", "1"]
    );
    assert!(asked
        .env
        .iter()
        .any(|(k, v)| k == "WAYLAND_DISPLAY" && v == "wayland-0"));
}

#[test]
fn no_layout_answer_is_an_error() {
    let system = Fake::new().fail("getLayout", 1);
    assert!(live_keys(&system, &screen(981)).is_err());
    let system = Fake::new()
        .answer("getLayout", r#"{"type":"u","data":[0]}"#)
        .fail("key-table", 1);
    assert!(live_keys(&system, &screen(981)).is_err());
}

#[test]
fn a_picture_is_taken_by_the_screen_owner_and_deleted_after_reading() {
    let dir = temp("shot");
    let mut system = Fake::new();
    system.shot = |path| std::fs::write(path, png_encode(&grey()).unwrap()).unwrap();
    assert_eq!(capture(&system, &screen(me()), &dir).unwrap(), grey());
    let ran = system.ran.borrow();
    assert_eq!(ran[0].as_uid, Some(me()));
    assert!(
        ran[0].env.contains(&("HOME".into(), "/home/someone".into())),
        "{:?}",
        ran[0].env
    );
    assert!(
        !Path::new(ran[0].argv.last().unwrap()).exists(),
        "the picture was left behind"
    );
}

#[test]
fn a_planted_link_or_someone_elses_file_is_not_read() {
    let dir = temp("planted");
    let mut system = Fake::new();
    system.shot = |path| {
        let secret = path.with_extension("secret");
        std::fs::write(&secret, png_encode(&grey()).unwrap()).unwrap();
        std::os::unix::fs::symlink(secret, path).unwrap();
    };
    assert!(capture(&system, &screen(me()), &dir).is_err());

    // The file belongs to this test's user, not to the screen's owner.
    let mut system = Fake::new();
    system.shot = |path| std::fs::write(path, png_encode(&grey()).unwrap()).unwrap();
    let error = capture(&system, &screen(me() + 1), &temp("owner")).unwrap_err();
    assert!(error.contains("owner"), "{error}");
}

#[test]
fn the_raw_picture_is_the_second_way() {
    let mut system = Fake::new().fail("spectacle", 124);
    system.raw = Ok(grey());
    assert_eq!(capture(&system, &screen(me()), &temp("raw")).unwrap(), grey());

    let mut system = Fake::new().fail("spectacle", 124);
    system.raw = Err("the picture on the card is tiled (modifier 0x200000000000001)".into());
    let error = capture(&system, &screen(me()), &temp("tiled")).unwrap_err();
    assert!(error.contains("tiled") && error.contains("124"), "{error}");
}

#[test]
fn caps_lock_is_read_from_the_keyboard_lights() {
    let leds = temp("leds");
    assert!(!caps_lock_on(&leds));
    std::fs::create_dir_all(leds.join("input1::capslock")).unwrap();
    std::fs::write(leds.join("input1::capslock/brightness"), "0\n").unwrap();
    assert!(!caps_lock_on(&leds));
    std::fs::write(leds.join("input1::capslock/brightness"), "1\n").unwrap();
    assert!(caps_lock_on(&leds));
}
