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
fn a_saved_password_is_typed_by_the_screen_tools_not_the_command_line() {
    // review N-812d: the command line cannot check that a password field has the focus (N-812b), so it would type a saved password
    // into any text box, where a picture shows it; only the AI's screen tools type one
    let refused = parse(&args("act password --name login")).unwrap_err();
    assert!(refused.contains("screen tools"), "{refused}");
    // saving, listing and removing are nisse's secrets now: Settings, under Secrets
    for line in ["password set login", "password list", "password remove login", "password set login hunter2"] {
        let error = parse(&args(line)).unwrap_err();
        assert!(error.contains("Secrets"), "{line}: {error}");
        assert!(!error.contains("hunter2"), "{error}");
    }
}

#[test]
fn the_key_table_is_asked_for_one_layout() {
    assert_eq!(parse(&args("key-table 1")).unwrap(), Command::KeyTable { group: 1 });
    assert!(parse(&args("key-table")).is_err());
    assert!(parse(&args("key-table x")).is_err());
}

#[test]
fn a_press_belongs_to_the_screen_tools_not_the_command_line() {
    let refused = parse(&args("act press")).unwrap_err();
    assert!(refused.contains("screen tools"), "{refused}");
}
