// SPDX-License-Identifier: GPL-2.0-or-later
use nisse_screen::proto::*;

#[test]
fn wire_shape_is_stable() {
    let line = encode_line(&Request { id: 7, op: Op::Ping });
    assert_eq!(line, "{\"id\":7,\"op\":\"ping\"}\n");
    let act = Request {
        id: 2,
        op: Op::Act(ActArgs {
            x: Some(10),
            y: Some(20),
            ..ActArgs::new(ActKind::DoubleClick)
        }),
    };
    let line = encode_line(&act);
    assert!(
        line.contains("\"op\":\"act\"") && line.contains("\"kind\":\"double_click\""),
        "{line}"
    );
    assert!(!line.contains("x2") && !line.contains("modifiers"), "{line}");
    assert_eq!(decode_line::<Request>(&line).unwrap(), act);
}

#[test]
fn every_op_round_trips() {
    let ops = [
        Op::Observe {
            region: Some(Rect { x: 1, y: 2, w: 3, h: 4 }),
        },
        Op::Observe { region: None },
        Op::Read {
            path: "snap-1.png".into(),
        },
        Op::Stop { engaged: true },
        Op::Approvals { waiting: false },
    ];
    for (id, op) in ops.into_iter().enumerate() {
        let request = Request { id: id as u64, op };
        assert_eq!(decode_line::<Request>(&encode_line(&request)).unwrap(), request);
    }
}

#[test]
fn bad_lines_are_errors() {
    assert!(decode_line::<Request>("not json").is_err());
    assert!(decode_line::<Request>(r#"{"id":1,"op":"explode"}"#).is_err());
    assert!(decode_line::<Request>(r#"{"op":"ping"}"#).is_err());
}

#[test]
fn a_parse_error_never_repeats_the_line() {
    // The line may hold typed text; the error goes into logs and replies.
    let error = decode_line::<Request>(r#"{"id":1,"op":"act","kind":"nope","text":"hunter2"}"#).unwrap_err();
    assert!(!error.contains("hunter2"), "{error}");
}

#[test]
fn debug_never_shows_typed_text() {
    let args = ActArgs {
        text: Some("hunter2".into()),
        ..ActArgs::new(ActKind::Type)
    };
    let shown = format!(
        "{:?}",
        Request {
            id: 1,
            op: Op::Act(args)
        }
    );
    assert!(!shown.contains("hunter2"), "{shown}");
    assert!(shown.contains("<7 chars>"), "{shown}");
}

#[test]
fn errors_name_their_kind() {
    let line = encode_line(&Response::err(3, ErrorKind::PersonActive, "someone is typing"));
    assert!(
        line.contains("\"ok\":false") && line.contains("\"kind\":\"person_active\""),
        "{line}"
    );
    assert!(!line.contains("result"), "{line}");
}

#[test]
fn a_password_never_shows_in_debug_output() {
    // N-706: the value travels with the act (the screen tools looked it up in the wallet); it is on the wire, never in Debug
    let act = Op::Act(ActArgs {
        name: Some("login".into()),
        secret: Some(Secret::new("hunter2")),
        ..ActArgs::new(ActKind::Password)
    });
    assert!(!format!("{act:?}").contains("hunter2"), "{act:?}");
    let line = encode_line(&Request { id: 2, op: act.clone() });
    assert!(
        line.contains(r#""kind":"password""#) && line.contains(r#""name":"login""#) && line.contains("hunter2"),
        "{line}"
    );
    assert_eq!(decode_line::<Request>(&line).unwrap().op, act);
    // the old calls for a store in the service are gone
    for gone in [r#"{"id":1,"op":"password_list"}"#, r#"{"id":1,"op":"password_set","name":"a","value":"b"}"#] {
        assert!(decode_line::<Request>(gone).is_err(), "{gone}");
    }
}
