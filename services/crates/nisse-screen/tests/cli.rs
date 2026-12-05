// SPDX-License-Identifier: GPL-2.0-or-later
use nisse_screen::cli::{parse, Command};
use nisse_screen::proto::*;

fn args(line: &str) -> Vec<String> {
    line.split_whitespace().map(str::to_string).collect()
}

fn send(line: &str) -> (Op, bool) {
    match parse(&args(line)).unwrap() {
        Command::Send { op, text_from_stdin } => (op, text_from_stdin),
        other => panic!("{other:?}"),
    }
}

#[test]
fn observe_read_stop_and_serve() {
    assert_eq!(send("observe").0, Op::Observe { region: None });
    let region = Rect {
        x: 1,
        y: 2,
        w: 30,
        h: 40,
    };
    assert_eq!(
        send("observe --region 1,2,30,40").0,
        Op::Observe { region: Some(region) }
    );
    assert_eq!(
        send("read snap-3.png").0,
        Op::Read {
            path: "snap-3.png".into()
        }
    );
    assert_eq!(send("stop on").0, Op::Stop { engaged: true });
    assert_eq!(send("stop off").0, Op::Stop { engaged: false });
    assert_eq!(parse(&args("serve")).unwrap(), Command::Serve);
}

#[test]
fn actions_take_positions_keys_and_modifiers() {
    let click = ActArgs {
        x: Some(5),
        y: Some(6),
        ..ActArgs::new(ActKind::Click)
    };
    assert_eq!(send("act click 5 6").0, Op::Act(click));
    let drag = ActArgs {
        x: Some(1),
        y: Some(2),
        x2: Some(3),
        y2: Some(4),
        modifiers: vec![Modifier::Ctrl, Modifier::Shift],
        ..ActArgs::new(ActKind::Drag)
    };
    assert_eq!(send("act drag 1 2 3 4 --mod ctrl --mod shift").0, Op::Act(drag));
    let scroll = ActArgs {
        x: Some(5),
        y: Some(6),
        dy: Some(-3),
        ..ActArgs::new(ActKind::Scroll)
    };
    assert_eq!(send("act scroll 5 6 --dy -3").0, Op::Act(scroll));
    let key = ActArgs {
        key: Some("ctrl+a".into()),
        ..ActArgs::new(ActKind::Key)
    };
    assert_eq!(send("act key --key ctrl+a").0, Op::Act(key));
    assert_eq!(send("act wait_settled").0, Op::Act(ActArgs::new(ActKind::WaitSettled)));
}

#[test]
fn text_comes_from_standard_input_and_never_from_an_argument() {
    let (op, from_stdin) = send("act type --text-stdin");
    assert_eq!((op, from_stdin), (Op::Act(ActArgs::new(ActKind::Type)), true));
    for line in ["act type hunter2", "act type --text hunter2", "act type"] {
        let error = parse(&args(line)).unwrap_err();
        assert!(!error.contains("hunter2"), "{error}");
    }
}

#[test]
fn nonsense_is_refused() {
    for line in [
        "",
        "dance",
        "act",
        "act hop",
        "act click 5",
        "act click x y",
        "observe --region 1,2",
        "stop maybe",
        "read",
    ] {
        assert!(parse(&args(line)).is_err(), "{line:?}");
    }
}

#[test]
fn passwords_are_never_taken_from_the_command_line() {
    assert_eq!(
        parse(&args("password set login")).unwrap(),
        Command::SavePassword { name: "login".into() }
    );
    assert_eq!(send("password list").0, Op::PasswordList);
    assert_eq!(
        send("password remove login").0,
        Op::PasswordRemove { name: "login".into() }
    );
    let named = ActArgs {
        name: Some("login".into()),
        ..ActArgs::new(ActKind::Password)
    };
    assert_eq!(send("act password --name login").0, Op::Act(named));
    let error = parse(&args("password set login hunter2")).unwrap_err();
    assert!(!error.contains("hunter2"), "{error}");
}

/// A terminal to type into: the far end for the program, ours to write to and to read what it echoes.
fn terminal() -> (std::fs::File, std::fs::File) {
    use std::os::fd::FromRawFd;
    let (mut ours, mut theirs) = (0, 0);
    // SAFETY: two writable ints and no name, settings or size.
    let rc = unsafe {
        libc::openpty(
            &mut ours,
            &mut theirs,
            std::ptr::null_mut(),
            std::ptr::null(),
            std::ptr::null(),
        )
    };
    assert_eq!(rc, 0);
    // SAFETY: both were just opened and are owned by nothing else.
    unsafe { (std::fs::File::from_raw_fd(ours), std::fs::File::from_raw_fd(theirs)) }
}

#[test]
fn a_password_typed_at_a_terminal_is_not_echoed() {
    use std::io::{Read, Write};
    use std::os::fd::AsRawFd;
    use std::process::{Command as Process, Stdio};

    let (mut ours, theirs) = terminal();
    let mut child = Process::new(env!("CARGO_BIN_EXE_nisse-screen"))
        .args(["password", "set", "login"])
        .stdin(theirs.try_clone().unwrap())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .unwrap();
    let mut stderr = child.stderr.take().unwrap();
    let mut said = Vec::new();
    let mut byte = [0];
    while !said.ends_with(b"Password: ") {
        assert_eq!(
            stderr.read(&mut byte).unwrap(),
            1,
            "no prompt: {}",
            String::from_utf8_lossy(&said)
        );
        said.push(byte[0]);
    }
    // The tab makes the service refuse it, so running this on a computer with nisse saves nothing.
    ours.write_all(b"hunter2\t\n").unwrap();
    stderr.read_to_end(&mut said).unwrap();
    let mut out = String::new();
    child.stdout.take().unwrap().read_to_string(&mut out).unwrap();
    child.wait().unwrap();
    // What the terminal showed.
    let mut echoed = [0u8; 256];
    // SAFETY: the descriptor is open; it only stops reads from waiting.
    unsafe { libc::fcntl(ours.as_raw_fd(), libc::F_SETFL, libc::O_NONBLOCK) };
    let n = ours.read(&mut echoed).unwrap_or(0);
    let shown = format!(
        "{}{out}{}",
        String::from_utf8_lossy(&echoed[..n]),
        String::from_utf8_lossy(&said)
    );
    assert!(!shown.contains("hunter2"), "{shown}");
    assert!(
        shown.contains("The AI could read it and approve administrator actions."),
        "{shown}"
    );
    drop(theirs);
}

#[test]
fn the_key_table_is_asked_for_one_layout() {
    assert_eq!(parse(&args("key-table 1")).unwrap(), Command::KeyTable { group: 1 });
    assert!(parse(&args("key-table")).is_err());
    assert!(parse(&args("key-table x")).is_err());
}
