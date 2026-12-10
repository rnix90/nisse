// SPDX-License-Identifier: GPL-2.0-or-later
use std::cell::RefCell;
use std::io;
use std::path::PathBuf;
use std::rc::Rc;
use std::time::{Duration, Instant};

use nisse_screen::eyes::{Account, Cmd, Output, System};
use nisse_screen::frame::{png_decode, Frame};
use nisse_screen::handler::*;
use nisse_screen::hands::{Device, Event};
use nisse_screen::keymap::KeyTable;
use nisse_screen::person::Person;
use nisse_screen::policy::Caller;
use nisse_screen::proto::*;

fn me() -> u32 {
    // SAFETY: always succeeds.
    unsafe { libc::geteuid() }
}

fn caller() -> Caller {
    Caller {
        uid: me(),
        wheel: true,
        remote: false,
        daemon: false,
    }
}

fn root() -> Caller {
    Caller {
        uid: 0,
        wheel: false,
        remote: false,
        daemon: false,
    }
}

/// What the fake computer shows and says.
#[derive(Clone)]
struct World {
    frame: Rc<RefCell<Frame>>,
    layout: Rc<RefCell<Option<&'static str>>>,
    events: Rc<RefCell<Vec<Event>>>,
    devices: Rc<RefCell<u32>>,
    dropped: Rc<RefCell<u32>>,
    log: Rc<RefCell<Vec<String>>>,
    /// A stop flag another connection writes once two keys' worth of events have gone out.
    stop_after_two: Rc<RefCell<Option<PathBuf>>>,
    /// How long ago the person last touched a real keyboard or mouse.
    person: Rc<RefCell<Option<Duration>>>,
    /// Set to watch the indicator's mark: how old it is at each picture, and each picture then ages it a minute, as if
    /// taking it had taken that long.
    mark: Rc<RefCell<Option<PathBuf>>>,
    mark_ages: Rc<RefCell<Vec<Option<Duration>>>>,
    /// The person touches the mouse once two keys' worth of events have gone out.
    person_after_two: Rc<RefCell<bool>>,
    /// How many events had gone out at each picture.
    captured_at: Rc<RefCell<Vec<usize>>>,
    /// The session on the screen.
    session: Rc<RefCell<&'static str>>,
    /// Another session takes the screen as the next picture is taken.
    switch_at_picture: Rc<RefCell<bool>>,
    /// The name of the account with the caller's number.
    account: Rc<RefCell<&'static str>>,
}

struct FakePerson(World);

impl Person for FakePerson {
    fn idle(&mut self) -> Option<Duration> {
        *self.0.person.borrow()
    }
}

struct FakeSystem(World);

impl System for FakeSystem {
    fn run(&self, cmd: &Cmd) -> io::Result<Output> {
        let line = cmd.argv.join(" ");
        let (code, stdout) = if line.contains("show-seat") {
            (0, format!("{}\n", self.0.session.borrow()))
        } else if line.contains("show-session") {
            (0, format!("User={}\nName=someone\nClass=user\n", me()))
        } else if line.contains("key-table") {
            match *self.0.layout.borrow() {
                Some(name) => (0, KeyTable::from_names(name, "").unwrap().to_json()),
                None => (1, String::new()),
            }
        } else if line.contains("getLayout") {
            (0, r#"{"type":"u","data":[0]}"#.to_string())
        } else {
            // No spectacle here: the handler falls back to the raw picture.
            (127, String::new())
        };
        Ok(Output { code, stdout })
    }

    fn account(&self, uid: u32) -> Option<Account> {
        Some(Account {
            uid,
            gid: uid,
            name: self.0.account.borrow().to_string(),
            home: "/home/someone".into(),
        })
    }

    fn raw_capture(&self) -> Result<Frame, String> {
        self.0.captured_at.borrow_mut().push(self.0.events.borrow().len());
        if *self.0.switch_at_picture.borrow() {
            *self.0.session.borrow_mut() = "2";
        }
        if let Some(mark) = self.0.mark.borrow().as_ref() {
            let file = std::fs::OpenOptions::new().write(true).open(mark).ok();
            let age = file
                .as_ref()
                .and_then(|f| f.metadata().ok()?.modified().ok()?.elapsed().ok());
            self.0.mark_ages.borrow_mut().push(age);
            if let Some(file) = file {
                let _ = file.set_modified(std::time::SystemTime::now() - Duration::from_secs(60));
            }
        }
        Ok(self.0.frame.borrow().clone())
    }
}

struct FakeDevice(World);

impl Device for FakeDevice {
    fn emit(&mut self, event: Event) -> io::Result<()> {
        self.0.events.borrow_mut().push(event);
        if self.0.events.borrow().len() == 2 && *self.0.person_after_two.borrow() {
            *self.0.person.borrow_mut() = Some(Duration::ZERO);
        }
        if self.0.events.borrow().len() == 2 {
            if let Some(flag) = self.0.stop_after_two.borrow().as_ref() {
                std::fs::write(flag, "")?;
            }
        }
        Ok(())
    }
}

impl Drop for FakeDevice {
    fn drop(&mut self) {
        *self.0.dropped.borrow_mut() += 1;
    }
}

fn setup(name: &str) -> (Service, World, Dirs) {
    let root = std::env::temp_dir().join(format!("nisse-handler-{name}-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&root);
    let dirs = Dirs {
        pictures: root.join("pictures"),
        shot: root.join("shot"),
        stop: root.join("stop"),
        approvals: root.join("approvals"),
        leds: root.join("leds"),
        remote_flag: root.join("remote"),
        active: root.join("active"),
        processes: root.join("proc"),
    };
    let world = World {
        frame: Rc::new(RefCell::new(Frame {
            w: 64,
            h: 40,
            rgb: vec![90; 64 * 40 * 3],
        })),
        layout: Rc::new(RefCell::new(Some("us"))),
        events: Rc::default(),
        devices: Rc::default(),
        dropped: Rc::default(),
        log: Rc::default(),
        stop_after_two: Rc::default(),
        person: Rc::default(),
        person_after_two: Rc::default(),
        mark: Rc::default(),
        mark_ages: Rc::default(),
        captured_at: Rc::default(),
        session: Rc::new(RefCell::new("1")),
        switch_at_picture: Rc::default(),
        account: Rc::new(RefCell::new("someone")),
    };
    let (for_device, for_log) = (world.clone(), world.log.clone());
    let service = Service::new(
        Box::new(FakeSystem(world.clone())),
        Box::new(move || {
            *for_device.devices.borrow_mut() += 1;
            Ok(Box::new(FakeDevice(for_device.clone())) as Box<dyn Device>)
        }),
        Box::new(FakePerson(world.clone())),
        dirs.clone(),
        Box::new(move |line| for_log.borrow_mut().push(line)),
    );
    (service, world, dirs)
}

fn ok(service: &mut Service, caller: &Caller, op: Op) -> serde_json::Value {
    let response = service.handle(caller, Request { id: 1, op });
    assert!(response.ok, "{:?}", response.error);
    response.result.unwrap()
}

fn err(service: &mut Service, caller: &Caller, op: Op) -> WireError {
    let response = service.handle(caller, Request { id: 1, op });
    assert!(!response.ok, "{:?}", response.result);
    response.error.unwrap()
}

fn observe() -> Op {
    Op::Observe { region: None }
}

fn click(x: i32, y: i32) -> Op {
    Op::Act(ActArgs {
        x: Some(x),
        y: Some(y),
        ..ActArgs::new(ActKind::Click)
    })
}

fn typing(text: &str) -> Op {
    Op::Act(ActArgs {
        text: Some(text.into()),
        ..ActArgs::new(ActKind::Type)
    })
}

fn picture(result: &serde_json::Value) -> PathBuf {
    PathBuf::from(result["screenshot_path"].as_str().unwrap())
}

#[test]
fn observe_saves_a_picture_only_its_caller_can_read() {
    use std::os::unix::fs::PermissionsExt;
    let (mut service, _, _) = setup("observe");
    let result = ok(&mut service, &caller(), observe());
    assert_eq!(
        (result["width"].as_u64(), result["height"].as_u64()),
        (Some(64), Some(40))
    );
    assert_eq!(
        (result["settled"].as_bool(), result["blank"].as_bool()),
        (Some(true), Some(false))
    );
    let path = picture(&result);
    assert_eq!(png_decode(&std::fs::read(&path).unwrap()).unwrap().w, 64);
    assert_eq!(std::fs::metadata(&path).unwrap().permissions().mode() & 0o777, 0o400);
}

#[test]
fn a_region_is_cut_out_and_a_black_screen_says_so() {
    let (mut service, world, _) = setup("region");
    let region = Rect {
        x: 10,
        y: 10,
        w: 20,
        h: 5,
    };
    let result = ok(&mut service, &caller(), Op::Observe { region: Some(region) });
    assert_eq!(
        (result["width"].as_u64(), result["height"].as_u64()),
        (Some(20), Some(5))
    );
    let outside = Op::Observe {
        region: Some(Rect {
            x: 60,
            y: 0,
            w: 20,
            h: 5,
        }),
    };
    assert_eq!(err(&mut service, &caller(), outside).kind, ErrorKind::Invalid);
    world.frame.borrow_mut().rgb.fill(0);
    assert_eq!(ok(&mut service, &caller(), observe())["blank"].as_bool(), Some(true));
}

#[test]
fn an_act_needs_a_picture_first_and_reports_no_effect() {
    let (mut service, world, _) = setup("act");
    assert_eq!(err(&mut service, &caller(), click(5, 5)).kind, ErrorKind::Invalid);
    assert_eq!(world.events.borrow().len(), 0);
    ok(&mut service, &caller(), observe());
    let result = ok(&mut service, &caller(), click(5, 5));
    assert_eq!(
        (result["no_effect"].as_bool(), result["resolved_x"].as_i64()),
        (Some(true), Some(5))
    );
    assert!(!world.events.borrow().is_empty());
}

#[test]
fn a_screen_that_changed_size_is_stale() {
    let (mut service, world, _) = setup("stale");
    ok(&mut service, &caller(), observe());
    *world.frame.borrow_mut() = Frame {
        w: 128,
        h: 80,
        rgb: vec![90; 128 * 80 * 3],
    };
    assert_eq!(err(&mut service, &caller(), click(5, 5)).kind, ErrorKind::Stale);
}

#[test]
fn read_serves_only_this_callers_pictures() {
    let (mut service, _, _) = setup("read");
    let name = picture(&ok(&mut service, &caller(), observe()))
        .file_name()
        .unwrap()
        .to_str()
        .unwrap()
        .to_string();
    let bytes = ok(&mut service, &caller(), Op::Read { path: name.clone() })["data_base64"]
        .as_str()
        .unwrap()
        .len();
    assert!(bytes > 40);
    for path in ["../x", "/etc/passwd", "snap-../1.png", "snap-999.png"] {
        assert_eq!(
            err(&mut service, &caller(), Op::Read { path: path.into() }).kind,
            ErrorKind::Invalid,
            "{path}"
        );
    }
    let other = Caller {
        uid: me() + 1,
        ..caller()
    };
    assert!(
        !service
            .handle(
                &other,
                Request {
                    id: 1,
                    op: Op::Read { path: name }
                }
            )
            .ok
    );
}

#[test]
fn only_the_last_twenty_pictures_are_kept() {
    let (mut service, _, dirs) = setup("keep");
    let first = picture(&ok(&mut service, &caller(), observe()));
    for _ in 0..20 {
        ok(&mut service, &caller(), observe());
    }
    assert!(!first.exists());
    assert_eq!(
        std::fs::read_dir(dirs.pictures.join(me().to_string())).unwrap().count(),
        20
    );
}

#[test]
fn a_stop_refuses_drops_the_devices_and_only_root_or_the_daemon_ends_it() {
    let (mut service, world, _) = setup("stop");
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), click(1, 1));
    ok(&mut service, &caller(), Op::Stop { engaged: true });
    assert_eq!(*world.dropped.borrow(), 1);
    for op in [observe(), click(1, 1)] {
        assert_eq!(err(&mut service, &caller(), op).kind, ErrorKind::Stopped);
    }
    assert_eq!(
        err(&mut service, &caller(), Op::Stop { engaged: false }).kind,
        ErrorKind::NotAllowed
    );
    // The daemon's release removes its own person's stop, not root's.
    ok(&mut service, &root(), Op::Stop { engaged: true });
    let daemon = Caller {
        daemon: true,
        ..caller()
    };
    ok(&mut service, &daemon, Op::Stop { engaged: false });
    assert_eq!(err(&mut service, &caller(), observe()).kind, ErrorKind::Stopped);
    ok(&mut service, &root(), Op::Stop { engaged: false });
    ok(&mut service, &caller(), observe());
}

#[test]
fn a_stop_in_the_middle_of_typing_presses_nothing_more() {
    let (mut service, world, dirs) = setup("midway");
    ok(&mut service, &caller(), observe());
    // The stop arrives while keys are going out.
    std::fs::create_dir_all(&dirs.stop).unwrap();
    *world.stop_after_two.borrow_mut() = Some(dirs.stop.join("1000"));
    assert_eq!(err(&mut service, &caller(), typing("abc")).kind, ErrorKind::Stopped);
    assert_eq!(*world.events.borrow(), [Event::Key(30, true), Event::Key(30, false)]);
}

#[test]
fn a_waiting_approval_refuses_input() {
    let (mut service, world, _) = setup("approval");
    ok(&mut service, &caller(), observe());
    let daemon = Caller {
        daemon: true,
        ..caller()
    };
    ok(&mut service, &daemon, Op::Approvals { waiting: true });
    assert_eq!(
        err(&mut service, &caller(), click(1, 1)).kind,
        ErrorKind::ApprovalWaiting
    );
    assert_eq!(world.events.borrow().len(), 0);
    ok(&mut service, &caller(), observe());
    ok(&mut service, &daemon, Op::Approvals { waiting: false });
    ok(&mut service, &caller(), click(1, 1));
}

#[test]
fn typing_needs_a_known_layout_and_caps_lock_off() {
    let (mut service, world, dirs) = setup("typing");
    *world.layout.borrow_mut() = None;
    let refused = err(&mut service, &caller(), typing("a"));
    assert!(refused.message.contains("layout is unknown"), "{}", refused.message);
    *world.layout.borrow_mut() = Some("us");
    std::fs::create_dir_all(dirs.leds.join("input1::capslock")).unwrap();
    std::fs::write(dirs.leds.join("input1::capslock/brightness"), "1\n").unwrap();
    let refused = err(&mut service, &caller(), typing("a"));
    assert!(refused.message.contains("Caps Lock"), "{}", refused.message);
    assert_eq!(world.events.borrow().len(), 0);
    let caps = Op::Act(ActArgs {
        key: Some("Caps_Lock".into()),
        ..ActArgs::new(ActKind::Key)
    });
    ok(&mut service, &caller(), caps);
}

#[test]
fn the_audit_has_positions_and_lengths_never_text() {
    let (mut service, world, _) = setup("audit");
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), click(7, 9));
    ok(&mut service, &caller(), typing("hello"));
    let letter = Op::Act(ActArgs {
        key: Some("shift+q".into()),
        ..ActArgs::new(ActKind::Key)
    });
    ok(&mut service, &caller(), letter);
    let enter = Op::Act(ActArgs {
        key: Some("Return".into()),
        ..ActArgs::new(ActKind::Key)
    });
    ok(&mut service, &caller(), enter);
    let log = world.log.borrow().join("\n");
    assert!(log.contains(&format!("uid={} observe", me())), "{log}");
    assert!(log.contains("act click x=7 y=9"), "{log}");
    assert!(log.contains("act type text_len=5"), "{log}");
    assert!(log.contains("key=shift+<char>") && log.contains("key=Return"), "{log}");
    assert!(!log.contains("hello") && !log.contains("shift+q"), "{log}");
    // A refusal is recorded too.
    ok(&mut service, &caller(), Op::Stop { engaged: true });
    err(&mut service, &caller(), click(1, 1));
    assert!(world.log.borrow().last().unwrap().contains("refused=stopped"));
}

#[test]
fn idle_devices_are_removed_and_made_again_when_needed() {
    let (mut service, world, _) = setup("idle");
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), click(1, 1));
    ok(&mut service, &caller(), click(1, 1));
    assert_eq!(*world.devices.borrow(), 1);
    service.tick(Instant::now() + Duration::from_secs(10));
    assert_eq!(*world.dropped.borrow(), 0);
    service.tick(Instant::now() + Duration::from_secs(31));
    assert_eq!(*world.dropped.borrow(), 1);
    ok(&mut service, &caller(), click(1, 1));
    assert_eq!(*world.devices.borrow(), 2);
}

#[test]
fn a_stop_recorded_by_another_connection_removes_the_devices_at_the_next_tick() {
    let (mut service, world, dirs) = setup("tick");
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), click(1, 1));
    apply_stop(&dirs, &caller(), true).unwrap();
    service.tick(Instant::now());
    assert_eq!(*world.dropped.borrow(), 1);
}

#[test]
fn the_person_comes_first() {
    let (mut service, world, _) = setup("person");
    ok(&mut service, &caller(), observe());
    *world.person.borrow_mut() = Some(Duration::from_secs(1));
    let refused = err(&mut service, &caller(), click(1, 1));
    assert_eq!(refused.kind, ErrorKind::PersonActive);
    assert!(world.events.borrow().is_empty(), "nothing was pressed");
    // Looking and waiting go on.
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), Op::Act(ActArgs::new(ActKind::WaitSettled)));
    // A few seconds after the last touch the AI may act again.
    *world.person.borrow_mut() = Some(Duration::from_secs(4));
    ok(&mut service, &caller(), click(1, 1));
}

#[test]
fn the_person_stops_an_action_already_running_and_nothing_stays_pressed() {
    let (mut service, world, _) = setup("person-mid");
    ok(&mut service, &caller(), observe());
    *world.person_after_two.borrow_mut() = true;
    let refused = err(&mut service, &caller(), typing("abcdef"));
    assert_eq!(refused.kind, ErrorKind::PersonActive);
    let events = world.events.borrow();
    let held = events.iter().fold(0i32, |n, event| match event {
        Event::Key(_, true) | Event::Button(_, true) => n + 1,
        Event::Key(_, false) | Event::Button(_, false) => n - 1,
        _ => n,
    });
    assert!(held <= 0, "a key stayed down: {events:?}");
    assert!(events.len() < 6, "the rest was not typed: {events:?}");
}

#[test]
fn an_act_leaves_a_mark_the_indicator_can_read_and_a_look_does_not() {
    use std::os::unix::fs::PermissionsExt;
    let (mut service, _, dirs) = setup("mark");
    let mark = dirs.active.join(me().to_string());
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), Op::Act(ActArgs::new(ActKind::WaitSettled)));
    assert!(!mark.exists());
    ok(&mut service, &caller(), click(1, 1));
    let written = std::fs::metadata(&mark).unwrap();
    assert!(written.modified().unwrap().elapsed().unwrap() < Duration::from_secs(5));
    assert_eq!(
        written.permissions().mode() & 0o777,
        0o644,
        "the person's daemon reads it"
    );
}

#[test]
fn the_mark_is_for_whose_screen_it_is_not_for_who_asked() {
    let (mut service, _, dirs) = setup("mark-owner");
    // A key needs no picture first, and a test cannot save one for root.
    let key = Op::Act(ActArgs {
        key: Some("Return".into()),
        ..ActArgs::new(ActKind::Key)
    });
    ok(&mut service, &root(), key);
    assert!(
        dirs.active.join(me().to_string()).exists(),
        "the person looking at the screen is the one to tell"
    );
    assert!(!dirs.active.join("0").exists());
}

#[test]
fn the_indicator_is_up_before_the_picture_an_act_is_judged_against_and_until_the_last() {
    // The indicator is on the screen too: if it came or went between the two pictures, an act that did nothing would
    // look as if it had.
    let (mut service, world, dirs) = setup("mark-first");
    ok(&mut service, &caller(), observe());
    *world.mark.borrow_mut() = Some(dirs.active.join(me().to_string()));
    ok(&mut service, &caller(), click(1, 1));
    let ages = world.mark_ages.borrow().clone();
    assert!(ages.len() >= 2, "{ages:?}");
    let first = ages[0].expect("marked before the first picture");
    assert!(
        first >= Duration::from_millis(700),
        "no time for the indicator to show: {first:?}"
    );
    for age in &ages[1..] {
        assert!(
            age.is_some_and(|a| a < Duration::from_secs(3)),
            "the indicator could have gone before this picture: {ages:?}"
        );
    }
}

#[test]
fn acts_in_a_row_do_not_wait_for_an_indicator_that_is_already_up() {
    let (mut service, world, dirs) = setup("mark-again");
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), click(1, 1));
    *world.mark.borrow_mut() = Some(dirs.active.join(me().to_string()));
    ok(&mut service, &caller(), click(1, 1));
    let first = world.mark_ages.borrow()[0].expect("marked");
    assert!(first < Duration::from_millis(700), "waited again: {first:?}");
}

#[test]
fn a_remote_caller_sees_nothing_until_the_choice_s_file_is_there() {
    let (mut service, _, dirs) = setup("remote");
    let remote = Caller {
        remote: true,
        ..caller()
    };
    assert_eq!(err(&mut service, &remote, observe()).kind, ErrorKind::NotAllowed);
    std::fs::create_dir_all(dirs.remote_flag.parent().unwrap()).unwrap();
    std::fs::write(&dirs.remote_flag, "").unwrap();
    ok(&mut service, &remote, observe());
    std::fs::remove_file(&dirs.remote_flag).unwrap();
    assert_eq!(err(&mut service, &remote, observe()).kind, ErrorKind::NotAllowed);
}

// N-706: a saved password is one of nisse's secrets in the person's wallet; the screen tools look it up and hand the value
// over with the act, so the service types what it is given and keeps nothing
fn password(name: &str, value: &str) -> Op {
    Op::Act(ActArgs {
        name: Some(name.into()),
        secret: Some(Secret::new(value)),
        ..ActArgs::new(ActKind::Password)
    })
}

#[test]
fn a_saved_password_is_typed_with_return_in_one_go() {
    let (mut by_hand, expected, _) = setup("password-by-hand");
    ok(&mut by_hand, &caller(), observe());
    ok(&mut by_hand, &caller(), typing("Ab1"));
    let enter = Op::Act(ActArgs {
        key: Some("Return".into()),
        ..ActArgs::new(ActKind::Key)
    });
    ok(&mut by_hand, &caller(), enter);

    let (mut service, world, _) = setup("password-typed");
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), password("login", "Ab1"));
    assert_eq!(*world.events.borrow(), *expected.events.borrow());
    // No picture between the first key and the last: only before anything and after everything.
    let all = world.events.borrow().len();
    assert!(
        world.captured_at.borrow().iter().all(|&n| n == 0 || n == all),
        "{:?} of {all}",
        world.captured_at.borrow()
    );
}

#[test]
fn a_password_the_layout_cannot_type_is_refused_without_saying_which_character() {
    let (mut service, world, _) = setup("password-unreachable");
    ok(&mut service, &caller(), observe());
    let refused = err(&mut service, &caller(), password("login", "ab\u{e9}"));
    assert_eq!(refused.kind, ErrorKind::Invalid);
    assert!(!refused.message.contains('\u{e9}'), "{}", refused.message);
    assert!(refused.message.contains("password"), "{}", refused.message);
    assert_eq!(
        world.events.borrow().len(),
        0,
        "nothing is typed, not even the part that could be"
    );
}

#[test]
fn a_password_act_takes_a_name_and_its_value_and_nothing_else() {
    let (mut service, world, _) = setup("password-only-name");
    ok(&mut service, &caller(), observe());
    let named = || ActArgs {
        name: Some("login".into()),
        secret: Some(Secret::new("abc")),
        ..ActArgs::new(ActKind::Password)
    };
    for extra in [
        ActArgs {
            text: Some("x".into()),
            ..named()
        },
        ActArgs {
            key: Some("Tab".into()),
            ..named()
        },
        ActArgs {
            x: Some(1),
            y: Some(1),
            ..named()
        },
        ActArgs {
            modifiers: vec![Modifier::Ctrl],
            ..named()
        },
        ActArgs { name: None, ..named() },
        ActArgs { secret: None, ..named() },
        ActArgs {
            secret: Some(Secret::new("")),
            ..named()
        },
    ] {
        assert_eq!(err(&mut service, &caller(), Op::Act(extra)).kind, ErrorKind::Invalid);
    }
    // a value on any other act is refused too: it would be typed or logged where it does not belong
    let typed = ActArgs {
        text: Some("x".into()),
        secret: Some(Secret::new("abc")),
        ..ActArgs::new(ActKind::Type)
    };
    assert_eq!(err(&mut service, &caller(), Op::Act(typed)).kind, ErrorKind::Invalid);
    assert_eq!(world.events.borrow().len(), 0);
}

#[test]
fn caps_lock_refuses_a_password_too() {
    let (mut service, world, dirs) = setup("password-caps");
    ok(&mut service, &caller(), observe());
    std::fs::create_dir_all(dirs.leds.join("input1::capslock")).unwrap();
    std::fs::write(dirs.leds.join("input1::capslock/brightness"), "1\n").unwrap();
    assert!(err(&mut service, &caller(), password("login", "abc"))
        .message
        .contains("Caps Lock"));
    assert_eq!(world.events.borrow().len(), 0);
}

#[test]
fn the_audit_names_a_password_and_never_its_value() {
    let (mut service, world, _) = setup("password-audit");
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), password("login", "Secretive1"));
    // A value put where the name belongs is not written down either.
    err(&mut service, &caller(), password("Secretive1", "x"));
    let log = world.log.borrow().join("\n");
    for wanted in ["act password name=login", "act password name=<invalid>"] {
        assert!(log.contains(wanted), "{wanted}: {log}");
    }
    assert!(!log.contains("Secretive") && !log.contains("text_len"), "{log}");
}

#[test]
fn a_position_from_another_sessions_picture_is_stale() {
    let (mut service, world, _) = setup("other-session");
    ok(&mut service, &caller(), observe());
    *world.session.borrow_mut() = "2";
    assert_eq!(err(&mut service, &caller(), click(1, 1)).kind, ErrorKind::Stale);
    assert!(world.events.borrow().is_empty());
}

#[test]
fn nothing_is_pressed_when_the_screen_changes_hands_during_an_action() {
    let (mut service, world, _) = setup("switch-midway");
    ok(&mut service, &caller(), observe());
    *world.switch_at_picture.borrow_mut() = true;
    assert_eq!(err(&mut service, &caller(), typing("abc")).kind, ErrorKind::Stale);
    assert!(world.events.borrow().is_empty());
}

#[test]
fn a_key_that_is_not_one_is_not_written_down() {
    let (mut service, world, _) = setup("bad-chord");
    ok(&mut service, &caller(), observe());
    for chord in ["hunter2+x", "ctrl+swordfish+y", "sesame"] {
        let key = ActArgs {
            key: Some(chord.into()),
            ..ActArgs::new(ActKind::Key)
        };
        err(&mut service, &caller(), Op::Act(key));
    }
    let log = world.log.borrow().join("\n");
    for secret in ["hunter2", "swordfish", "sesame"] {
        assert!(!log.contains(secret), "{log}");
    }
    assert!(log.contains("key=ctrl+<other>+<char>"), "{log}");
}

// N-612: a control pressed by its name. The service is asked first, like any act: the kill switch, the person at the keyboard
// and the audit apply; it touches no device (the screen tools press the control through the accessibility tree on its yes).
fn press(control: &str) -> Op {
    Op::Act(ActArgs {
        control: Some(control.into()),
        ..ActArgs::new(ActKind::Press)
    })
}

#[test]
fn a_press_is_allowed_and_recorded_by_the_controls_name_without_touching_a_device() {
    let (mut service, world, _) = setup("press");
    ok(&mut service, &caller(), observe());
    ok(&mut service, &caller(), press("Save As..."));
    assert!(world.events.borrow().is_empty(), "the service pressed nothing itself");
    let log = world.log.borrow().join("\n");
    assert!(log.contains("act press control=Save As..."), "{log}");
}

// N-812d (review of N-812a): a press marks the screen as in use like any act, so the daemon can tell that a click on one of the
// panel's person-only controls came from the AI and refuse it while the person's password is still kept.
#[test]
fn a_press_marks_the_screen_as_in_use() {
    let (mut service, _, dirs) = setup("press-mark");
    ok(&mut service, &caller(), observe());
    let mark = dirs.active.join(me().to_string());
    let _ = std::fs::remove_file(&mark);
    ok(&mut service, &caller(), press("Save"));
    assert!(mark.exists(), "a press leaves no mark");
}

#[test]
fn a_press_takes_a_controls_name_and_nothing_else() {
    let (mut service, world, _) = setup("press-only");
    ok(&mut service, &caller(), observe());
    for bad in [
        ActArgs::new(ActKind::Press),
        ActArgs { control: Some(String::new()), ..ActArgs::new(ActKind::Press) },
        ActArgs { control: Some("a\nb".into()), ..ActArgs::new(ActKind::Press) },
        ActArgs { control: Some("x".repeat(101)), ..ActArgs::new(ActKind::Press) },
        ActArgs { control: Some("Yes".into()), text: Some("x".into()), ..ActArgs::new(ActKind::Press) },
        ActArgs { control: Some("Yes".into()), x: Some(1), y: Some(1), ..ActArgs::new(ActKind::Press) },
        // a control's name on any other act is refused
        ActArgs { control: Some("Yes".into()), x: Some(1), y: Some(1), ..ActArgs::new(ActKind::Click) },
    ] {
        assert_eq!(err(&mut service, &caller(), Op::Act(bad)).kind, ErrorKind::Invalid);
    }
    assert!(world.events.borrow().is_empty());
}

#[test]
fn the_person_and_the_kill_switch_stop_a_press_too() {
    let (mut service, world, _) = setup("press-person");
    ok(&mut service, &caller(), observe());
    *world.person.borrow_mut() = Some(Duration::from_secs(1));
    assert_eq!(err(&mut service, &caller(), press("Yes")).kind, ErrorKind::PersonActive);
    *world.person.borrow_mut() = Some(Duration::from_secs(4));
    ok(&mut service, &caller(), Op::Stop { engaged: true });
    assert_eq!(err(&mut service, &caller(), press("Yes")).kind, ErrorKind::Stopped);
}

// N-812d (review of N-812a, S1): while polkit's password box is up (its root helper runs, seen 2026-12-10:
// /usr/lib/polkit-1/polkit-agent-helper-1 USER), the service types, presses and clicks nothing, whoever asks: the AI's screen
// tools, the command line or a client of its own. The box is the person's to answer. Looking and waiting go on.
fn password_box(dirs: &Dirs, up: bool) {
    let proc = dirs.processes.join("4049");
    if up {
        std::fs::create_dir_all(&proc).unwrap();
        std::fs::write(proc.join("cmdline"), b"/usr/lib/polkit-1/polkit-agent-helper-1\0tester\0").unwrap();
    } else {
        let _ = std::fs::remove_dir_all(&proc);
    }
}

#[test]
fn nothing_is_typed_pressed_or_clicked_while_a_password_box_is_up() {
    let (mut service, world, dirs) = setup("password-box");
    std::fs::create_dir_all(dirs.processes.join("1")).unwrap();
    std::fs::write(dirs.processes.join("1").join("cmdline"), b"/usr/lib/systemd/systemd\0").unwrap();
    ok(&mut service, &caller(), observe());
    password_box(&dirs, true);
    for act in [
        ActArgs { text: Some("hunter2".into()), ..ActArgs::new(ActKind::Type) },
        ActArgs { key: Some("Return".into()), ..ActArgs::new(ActKind::Key) },
        ActArgs { x: Some(10), y: Some(10), ..ActArgs::new(ActKind::Click) },
        ActArgs { control: Some("OK".into()), ..ActArgs::new(ActKind::Press) },
    ] {
        let refused = err(&mut service, &caller(), Op::Act(act));
        assert_eq!(refused.kind, ErrorKind::Invalid);
        assert!(refused.message.contains("password box"), "{}", refused.message);
    }
    assert!(world.events.borrow().is_empty(), "nothing reached the device");
    ok(&mut service, &caller(), observe());
    password_box(&dirs, false);
    ok(&mut service, &caller(), Op::Act(ActArgs { key: Some("Return".into()), ..ActArgs::new(ActKind::Key) }));
    assert!(!world.events.borrow().is_empty());
}

// N-812d (review, S8): observe looks at the session again once the picture is taken; one that changed hands meanwhile (another
// person switched in) gives no picture, since the fallback reads whatever the card shows
#[test]
fn a_picture_taken_while_another_session_took_the_screen_is_not_given() {
    let (mut service, world, dirs) = setup("observe-switch");
    *world.switch_at_picture.borrow_mut() = true;
    assert_eq!(err(&mut service, &caller(), observe()).kind, ErrorKind::Stale);
    let saved = std::fs::read_dir(dirs.pictures.join(caller().uid.to_string())).map(|d| d.count()).unwrap_or(0);
    assert_eq!(saved, 0, "no picture was saved for the caller");
}
