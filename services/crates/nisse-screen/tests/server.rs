// SPDX-License-Identifier: GPL-2.0-or-later
use std::io::{self, BufRead, BufReader, Write};
use std::os::unix::net::{UnixListener, UnixStream};
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use nisse_screen::eyes::{Account, Cmd, Output, System};
use nisse_screen::frame::Frame;
use nisse_screen::handler::{Dirs, Service};
use nisse_screen::hands::{Device, Event};
use nisse_screen::person::Person;
use nisse_screen::policy::Caller;
use nisse_screen::proto::*;
use nisse_screen::server::{call, remote_from, serve};

fn me() -> u32 {
    // SAFETY: always succeeds.
    unsafe { libc::geteuid() }
}

struct FakeSystem;

impl System for FakeSystem {
    fn run(&self, cmd: &Cmd) -> io::Result<Output> {
        let line = cmd.argv.join(" ");
        let (code, stdout) = if line.contains("show-seat") {
            (0, "1\n".to_string())
        } else if line.contains("show-session") {
            (0, format!("User={}\nName=someone\nClass=user\n", me()))
        } else if line.contains("getLayoutsList") {
            (0, r#"{"type":"a(sss)","data":[[["us","","x"]]]}"#.to_string())
        } else if line.contains("getLayout") {
            (0, r#"{"type":"u","data":[0]}"#.to_string())
        } else {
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
        Ok(Frame {
            w: 64,
            h: 40,
            rgb: vec![90; 64 * 40 * 3],
        })
    }
}

/// Takes its time over every key, so that a second connection can arrive in the middle of typing.
struct SlowDevice(Arc<Mutex<Vec<Event>>>);

impl Device for SlowDevice {
    fn emit(&mut self, event: Event) -> io::Result<()> {
        self.0.lock().unwrap().push(event);
        std::thread::sleep(Duration::from_millis(10));
        Ok(())
    }
}

type Log = Arc<Mutex<Vec<String>>>;

fn start(name: &str) -> (PathBuf, Arc<Mutex<Vec<Event>>>, Log) {
    let root = std::env::temp_dir().join(format!("nisse-server-{name}-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&root);
    std::fs::create_dir_all(&root).unwrap();
    let socket = root.join("sock");
    let listener = UnixListener::bind(&socket).unwrap();
    let dirs = Dirs {
        pictures: root.join("pictures"),
        shot: root.join("shot"),
        stop: root.join("stop"),
        approvals: root.join("approvals"),
        leds: root.join("leds"),
        remote_flag: root.join("remote"),
        active: root.join("active"),
        passwords: root.join("passwords"),
    };
    let events: Arc<Mutex<Vec<Event>>> = Arc::default();
    let log: Log = Arc::default();
    let (for_device, for_log, service_dirs) = (events.clone(), log.clone(), dirs.clone());
    std::thread::spawn(move || {
        let log = for_log.clone();
        let make = move || {
            Service::new(
                Box::new(FakeSystem),
                Box::new(move || Ok(Box::new(SlowDevice(for_device.clone())) as Box<dyn Device>)),
                Box::new(NoOne),
                service_dirs,
                Box::new(move |line| log.lock().unwrap().push(line)),
            )
        };
        let identify = |_: &UnixStream| {
            Ok(Caller {
                uid: me(),
                wheel: true,
                remote: false,
                daemon: false,
            })
        };
        serve(listener, dirs, make, identify, move |line| {
            for_log.lock().unwrap().push(line)
        })
        .unwrap();
    });
    (socket, events, log)
}

/// Nobody is at this computer.
struct NoOne;

impl Person for NoOne {
    fn idle(&mut self) -> Option<std::time::Duration> {
        None
    }
}

fn typing(text: &str) -> Op {
    Op::Act(ActArgs {
        text: Some(text.into()),
        ..ActArgs::new(ActKind::Type)
    })
}

#[test]
fn requests_are_answered_over_the_socket() {
    let (socket, _, _) = start("answers");
    assert!(call(&socket, Op::Ping).unwrap().ok);
    let seen = call(&socket, Op::Observe { region: None }).unwrap();
    assert_eq!(seen.result.unwrap()["width"].as_u64(), Some(64));
}

#[test]
fn one_connection_can_ask_more_than_once_and_a_bad_line_is_not_echoed() {
    let (socket, _, _) = start("lines");
    let stream = UnixStream::connect(&socket).unwrap();
    let mut reader = BufReader::new(stream.try_clone().unwrap());
    let mut ask = |line: &str| {
        (&stream).write_all(line.as_bytes()).unwrap();
        let mut reply = String::new();
        reader.read_line(&mut reply).unwrap();
        decode_line::<Response>(&reply).unwrap()
    };
    assert!(ask("{\"id\":1,\"op\":\"ping\"}\n").ok);
    let refused = ask("{\"id\":2,\"op\":\"act\",\"kind\":\"hunter2\"}\n");
    assert_eq!(refused.error.as_ref().unwrap().kind, ErrorKind::Invalid);
    assert!(!format!("{refused:?}").contains("hunter2"), "{refused:?}");
    assert!(ask("{\"id\":3,\"op\":\"ping\"}\n").ok);
}

#[test]
fn an_endless_line_ends_the_connection() {
    let (socket, _, _) = start("endless");
    let mut stream = UnixStream::connect(&socket).unwrap();
    // The service may close while this is still being written.
    let _ = stream.write_all(&vec![b'x'; 256 * 1024]);
    let mut reply = String::new();
    let _ = BufReader::new(&stream).read_line(&mut reply);
    assert!(reply.is_empty() || reply.contains("invalid"), "{reply}");
    assert!(call(&socket, Op::Ping).unwrap().ok);
}

#[test]
fn a_stop_from_a_second_connection_ends_an_action_at_once() {
    let (socket, events, log) = start("stop");
    call(&socket, Op::Observe { region: None }).unwrap();
    let typist = {
        let socket = socket.clone();
        std::thread::spawn(move || call(&socket, typing(&"a".repeat(400))).unwrap())
    };
    while events.lock().unwrap().len() < 4 {
        std::thread::sleep(Duration::from_millis(5));
    }
    assert!(call(&socket, Op::Stop { engaged: true }).unwrap().ok);
    let answer = typist.join().unwrap();
    assert_eq!(answer.error.unwrap().kind, ErrorKind::Stopped);
    assert!(events.lock().unwrap().len() < 700, "it typed on after the stop");
    assert!(
        log.lock().unwrap().iter().any(|l| l.ends_with(" stop on")),
        "{:?}",
        log.lock().unwrap()
    );
}

#[test]
fn a_caller_in_a_login_session_is_as_remote_as_that_session() {
    let scope = "0::/user.slice/user-1000.slice/session-7.scope\n";
    let none = || vec![];
    assert!(remote_from(scope, |id| Some(id == "7"), none));
    assert!(!remote_from(scope, |_| Some(false), none));
    // Not knowing counts as remote.
    assert!(remote_from(scope, |_| None, none));
}

#[test]
fn a_user_service_is_remote_while_its_person_has_a_remote_login() {
    let service = "0::/user.slice/user-1000.slice/user@1000.service/app.slice/nisse-daemon.service\n";
    let sessions = || vec!["2".to_string(), "9".to_string()];
    assert!(!remote_from(service, |_| Some(false), sessions));
    assert!(remote_from(service, |id| Some(id == "9"), sessions));
    assert!(!remote_from(service, |_| None, Vec::new));
    // A unit a person names like a login session is still only a user service.
    let named = "0::/user.slice/user-1000.slice/user@1000.service/user.slice/user-1000.slice/session-2.scope
";
    assert!(remote_from(named, |id| Some(id == "9"), sessions));
}
