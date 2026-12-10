// SPDX-License-Identifier: GPL-2.0-or-later
//! Review N-812d (S13): the service keeps accepting after an accept() error. Any local account could open connections until the
//! descriptor limit was hit, and the error then ended the service (and, with the start limit, left it down). In a file of its own
//! because it lowers the process's descriptor limit.

use std::io;
use std::os::unix::net::{UnixListener, UnixStream};
use std::time::{Duration, Instant};

use nisse_screen::eyes::{Account, Cmd, Output, System};
use nisse_screen::frame::Frame;
use nisse_screen::handler::{Dirs, Service};
use nisse_screen::hands::{Device, Event};
use nisse_screen::person::Person;
use nisse_screen::policy::Caller;
use nisse_screen::proto::Op;
use nisse_screen::server::{call, serve};

struct Nothing;

impl System for Nothing {
    fn run(&self, _cmd: &Cmd) -> io::Result<Output> {
        Ok(Output { code: 127, stdout: String::new() })
    }
    fn account(&self, _uid: u32) -> Option<Account> {
        None
    }
    fn raw_capture(&self) -> Result<Frame, String> {
        Err("no screen".into())
    }
}

struct NoDevice;

impl Device for NoDevice {
    fn emit(&mut self, _event: Event) -> io::Result<()> {
        Ok(())
    }
}

struct NoOne;

impl Person for NoOne {
    fn idle(&mut self) -> Option<Duration> {
        None
    }
}

fn limit() -> libc::rlimit {
    let mut now = libc::rlimit { rlim_cur: 0, rlim_max: 0 };
    // SAFETY: a plain query into a struct of the right type.
    unsafe { libc::getrlimit(libc::RLIMIT_NOFILE, &mut now) };
    now
}

fn set_limit(to: &libc::rlimit) {
    // SAFETY: as above; lowering the soft limit, or putting it back, is always allowed.
    unsafe { libc::setrlimit(libc::RLIMIT_NOFILE, to) };
}

#[test]
fn running_out_of_descriptors_does_not_end_the_service() {
    let root = std::env::temp_dir().join(format!("nisse-accept-{}", std::process::id()));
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
        processes: root.join("proc"),
    };
    let service_dirs = dirs.clone();
    std::thread::spawn(move || {
        let make = move || {
            Service::new(
                Box::new(Nothing),
                Box::new(|| Ok(Box::new(NoDevice) as Box<dyn Device>)),
                Box::new(NoOne),
                service_dirs,
                Box::new(|_| {}),
            )
        };
        // SAFETY: always succeeds.
        let uid = unsafe { libc::geteuid() };
        let identify = move |_: &UnixStream| Ok(Caller { uid, wheel: true, remote: false, daemon: false });
        let _ = serve(listener, dirs, make, identify, |_| {});
    });
    assert!(call(&socket, Op::Ping).unwrap().ok);

    // fill the table: each connection is a descriptor here and one more where the service accepts it
    let was = limit();
    let open = std::fs::read_dir("/proc/self/fd").unwrap().count() as u64;
    set_limit(&libc::rlimit { rlim_cur: open + 24, rlim_max: was.rlim_max });
    let mut clients = Vec::new();
    while let Ok(client) = UnixStream::connect(&socket) {
        clients.push(client);
        if clients.len() > 200 {
            break;
        }
    }
    // the service meets the limit at accept()
    std::thread::sleep(Duration::from_millis(500));
    drop(clients);
    set_limit(&was);

    let deadline = Instant::now() + Duration::from_secs(10);
    loop {
        match call(&socket, Op::Ping) {
            Ok(reply) if reply.ok => break,
            other => assert!(Instant::now() < deadline, "the service stopped answering: {other:?}"),
        }
        std::thread::sleep(Duration::from_millis(100));
    }
    std::fs::remove_dir_all(&root).ok();
}
