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
}

struct FakeSystem(World);

impl System for FakeSystem {
    fn run(&self, cmd: &Cmd) -> io::Result<Output> {
        let line = cmd.argv.join(" ");
        let (code, stdout) = if line.contains("show-seat") {
            (0, "1\n".to_string())
        } else if line.contains("show-session") {
            (0, format!("User={}\nName=someone\nClass=user\n", me()))
        } else if line.contains("getLayoutsList") {
            match *self.0.layout.borrow() {
                Some(name) => (0, format!(r#"{{"type":"a(sss)","data":[[["{name}","","x"]]]}}"#)),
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
            name: "someone".into(),
            home: "/home/someone".into(),
        })
    }

    fn raw_capture(&self) -> Result<Frame, String> {
        Ok(self.0.frame.borrow().clone())
    }
}

struct FakeDevice(World);

impl Device for FakeDevice {
    fn emit(&mut self, event: Event) -> io::Result<()> {
        self.0.events.borrow_mut().push(event);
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
    };
    let (for_device, for_log) = (world.clone(), world.log.clone());
    let service = Service::new(
        Box::new(FakeSystem(world.clone())),
        Box::new(move || {
            *for_device.devices.borrow_mut() += 1;
            Ok(Box::new(FakeDevice(for_device.clone())) as Box<dyn Device>)
        }),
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
