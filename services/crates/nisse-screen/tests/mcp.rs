// SPDX-License-Identifier: GPL-2.0-or-later
//! The AI's tools (MCP over standard input and output), against a fake screen service.

use std::cell::RefCell;
use std::rc::Rc;

use base64::Engine;
use nisse_screen::frame::{png_decode, png_encode, shrink, Frame};
use nisse_screen::mcp::{Mcp, Screen, MAX_EDGE};
use nisse_screen::proto::{ActKind, ErrorKind, Op, Rect, WireError};
use serde_json::{json, Value};

type Seen = Rc<RefCell<Vec<Op>>>;

/// A screen of a given size that records what it is asked.
struct Fake {
    size: (u32, u32),
    shown: (u32, u32),
    seen: Seen,
    refuse: Option<ErrorKind>,
}

impl Screen for Fake {
    fn call(&mut self, op: Op) -> Result<Value, WireError> {
        self.seen.borrow_mut().push(op.clone());
        if let Some(kind) = self.refuse {
            return Err(WireError::new(kind, "Screen control is stopped."));
        }
        Ok(match op {
            Op::Observe { region } => {
                self.shown = region.map_or(self.size, |r| (r.w as u32, r.h as u32));
                json!({ "snapshot": 1, "settled": true, "frame_change": 0.0, "width": self.shown.0,
                        "height": self.shown.1, "screenshot_path": "/run/p/snap-1.png", "blank": false })
            }
            Op::Read { .. } => {
                let (w, h) = self.shown;
                let frame = Frame {
                    w,
                    h,
                    rgb: vec![90; (w * h * 3) as usize],
                };
                let bytes = png_encode(&frame).unwrap();
                json!({ "data_base64": base64::engine::general_purpose::STANDARD.encode(bytes) })
            }
            _ => json!({ "resolved_x": 1, "resolved_y": 2, "frame_change": 0.5, "settled": true, "no_effect": false }),
        })
    }
}

fn mcp(size: (u32, u32)) -> (Mcp<Fake>, Seen) {
    let seen = Seen::default();
    let fake = Fake {
        size,
        shown: size,
        seen: Rc::clone(&seen),
        refuse: None,
    };
    (Mcp::new(fake), seen)
}

fn ask(server: &mut Mcp<Fake>, method: &str, params: Value) -> Value {
    let line = json!({ "jsonrpc": "2.0", "id": 7, "method": method, "params": params }).to_string();
    let answer = server.handle(&line).expect("a request is answered");
    let value: Value = serde_json::from_str(&answer).unwrap();
    assert_eq!(value["id"], 7);
    value
}

fn tool(server: &mut Mcp<Fake>, name: &str, arguments: Value) -> Value {
    ask(server, "tools/call", json!({ "name": name, "arguments": arguments }))["result"].clone()
}

fn picture(result: &Value) -> Frame {
    let image = result["content"]
        .as_array()
        .unwrap()
        .iter()
        .find(|c| c["type"] == "image")
        .expect("a picture");
    assert_eq!(image["mimeType"], "image/png");
    png_decode(
        &base64::engine::general_purpose::STANDARD
            .decode(image["data"].as_str().unwrap())
            .unwrap(),
    )
    .unwrap()
}

fn acts(seen: &Seen) -> Vec<nisse_screen::proto::ActArgs> {
    seen.borrow()
        .iter()
        .filter_map(|op| match op {
            Op::Act(args) => Some(args.clone()),
            _ => None,
        })
        .collect()
}

#[test]
fn it_introduces_itself_and_lists_three_tools() {
    let (mut server, _) = mcp((1280, 800));
    let hello = ask(&mut server, "initialize", json!({ "protocolVersion": "2025-06-18" }));
    assert_eq!(hello["result"]["protocolVersion"], "2025-06-18");
    assert_eq!(hello["result"]["serverInfo"]["name"], "nisse-screen");
    assert!(hello["result"]["capabilities"]["tools"].is_object());
    assert_eq!(
        server.handle(r#"{"jsonrpc":"2.0","method":"notifications/initialized"}"#),
        None
    );
    let list = ask(&mut server, "tools/list", json!({}));
    let tools = list["result"]["tools"].as_array().unwrap();
    let names: Vec<&str> = tools.iter().map(|t| t["name"].as_str().unwrap()).collect();
    assert_eq!(names, ["observe", "look", "act"]);
    let act = tools[2]["description"].as_str().unwrap();
    for word in ["ask", "Send", "Buy", "Delete"] {
        assert!(act.contains(word), "the AI is told to ask first: {act}");
    }
    assert!(tools.iter().all(|t| t["inputSchema"]["type"] == "object"));
}

#[test]
fn look_and_observe_come_back_with_the_picture() {
    let (mut server, seen) = mcp((1280, 800));
    for name in ["observe", "look"] {
        let result = tool(&mut server, name, json!({}));
        assert_eq!(result["isError"], false);
        let frame = picture(&result);
        assert_eq!((frame.w, frame.h), (1280, 800), "a small screen is shown as it is");
        let text = result["content"][0]["text"].as_str().unwrap();
        assert!(
            text.contains("1280") && !text.contains("snap-1.png"),
            "the file's name is of no use to it: {text}"
        );
    }
    assert_eq!(seen.borrow()[0], Op::Observe { region: None });
}

#[test]
fn a_large_screen_is_shrunk_and_positions_are_mapped_back() {
    let (mut server, seen) = mcp((3840, 2160));
    let frame = picture(&tool(&mut server, "observe", json!({})));
    assert_eq!((frame.w, frame.h), (MAX_EDGE, 882));
    tool(
        &mut server,
        "act",
        json!({ "kind": "drag", "x": 784, "y": 441, "x2": 1567, "y2": 881 }),
    );
    let act = &acts(&seen)[0];
    assert_eq!(act.kind, ActKind::Drag);
    assert_eq!(
        (act.x, act.y),
        (Some(1920), Some(1080)),
        "the middle of the picture is the middle of the screen"
    );
    let (x2, y2) = (act.x2.unwrap(), act.y2.unwrap());
    assert!(
        (3836..3840).contains(&x2) && (2156..2160).contains(&y2),
        "the far corner stays on the screen: {x2},{y2}"
    );
}

#[test]
fn positions_in_a_region_are_positions_on_the_screen() {
    let (mut server, seen) = mcp((1280, 800));
    tool(&mut server, "observe", json!({}));
    let frame = picture(&tool(
        &mut server,
        "look",
        json!({ "region": { "x": 100, "y": 200, "w": 300, "h": 100 } }),
    ));
    assert_eq!((frame.w, frame.h), (300, 100));
    assert!(seen.borrow().contains(&Op::Observe {
        region: Some(Rect {
            x: 100,
            y: 200,
            w: 300,
            h: 100
        })
    }));
    tool(&mut server, "act", json!({ "kind": "click", "x": 10, "y": 20 }));
    assert_eq!((acts(&seen)[0].x, acts(&seen)[0].y), (Some(110), Some(220)));
}

#[test]
fn typing_keys_scrolling_and_held_keys_go_through_as_given() {
    let (mut server, seen) = mcp((3840, 2160));
    tool(&mut server, "observe", json!({}));
    tool(&mut server, "act", json!({ "kind": "type", "text": "Hello" }));
    tool(&mut server, "act", json!({ "kind": "key", "key": "ctrl+l" }));
    tool(
        &mut server,
        "act",
        json!({ "kind": "scroll", "dy": 3, "modifiers": ["ctrl"] }),
    );
    let acts = acts(&seen);
    assert_eq!(acts[0].text.as_deref(), Some("Hello"));
    assert_eq!(acts[1].key.as_deref(), Some("ctrl+l"));
    assert_eq!(acts[2].dy, Some(3), "an amount, not a position: never scaled");
    assert_eq!(acts[2].modifiers.len(), 1);
}

#[test]
fn pointing_before_having_seen_a_picture_is_refused() {
    // Without a picture of its own there is nothing to map a position from; a wrong click is worse than a refusal.
    let (mut server, seen) = mcp((3840, 2160));
    for (name, arguments) in [
        ("act", json!({ "kind": "click", "x": 1, "y": 1 })),
        ("look", json!({ "region": { "x": 0, "y": 0, "w": 10, "h": 10 } })),
    ] {
        let result = tool(&mut server, name, arguments);
        assert_eq!(result["isError"], true);
        assert!(result["content"][0]["text"].as_str().unwrap().contains("Observe first"));
    }
    assert!(seen.borrow().is_empty());
}

#[test]
fn a_refusal_is_a_tool_error_that_says_why_and_never_repeats_typed_text() {
    let seen = Seen::default();
    let mut server = Mcp::new(Fake {
        size: (10, 10),
        shown: (10, 10),
        seen,
        refuse: Some(ErrorKind::Stopped),
    });
    for (name, arguments) in [
        ("observe", json!({})),
        ("act", json!({ "kind": "type", "text": "s3cret-words" })),
    ] {
        let result = tool(&mut server, name, arguments);
        assert_eq!(result["isError"], true);
        let text = result["content"][0]["text"].as_str().unwrap();
        assert!(text.contains("stopped") && !text.contains("s3cret"), "{text}");
    }
    let bad = tool(&mut server, "act", json!({ "kind": "fly", "text": "s3cret-words" }));
    assert_eq!(bad["isError"], true);
    assert!(!bad.to_string().contains("s3cret"));
}

#[test]
fn what_it_does_not_know_is_an_error_not_silence() {
    let (mut server, _) = mcp((10, 10));
    assert_eq!(ask(&mut server, "resources/list", json!({}))["error"]["code"], -32601);
    assert_eq!(tool(&mut server, "fly", json!({}))["isError"], true);
    assert_eq!(ask(&mut server, "ping", json!({}))["result"], json!({}));
    let answer: Value = serde_json::from_str(&server.handle("not json").unwrap()).unwrap();
    assert_eq!(answer["error"]["code"], -32700);
}

#[test]
fn shrinking_averages_the_pixels_it_merges() {
    let rgb = [[0u8, 0, 0], [200, 100, 50], [0, 0, 0], [200, 100, 50]].concat();
    let small = shrink(&Frame { w: 4, h: 1, rgb }, 2);
    assert_eq!((small.w, small.h), (2, 1));
    assert_eq!(small.rgb, [100, 50, 25, 100, 50, 25]);
    let same = Frame {
        w: 2,
        h: 2,
        rgb: vec![7; 12],
    };
    assert_eq!(shrink(&same, 1568), same);
}

#[test]
fn the_act_tool_types_a_saved_password_by_name() {
    let (mut server, seen) = mcp((1280, 800));
    let listed = ask(&mut server, "tools/list", json!({}))["result"].clone();
    let act = listed["tools"]
        .as_array()
        .unwrap()
        .iter()
        .find(|t| t["name"] == "act")
        .unwrap()
        .clone();
    let kinds = act["inputSchema"]["properties"]["kind"]["enum"]
        .as_array()
        .unwrap()
        .clone();
    assert!(kinds.contains(&json!("password")), "{kinds:?}");
    assert!(act["inputSchema"]["properties"]["name"].is_object(), "{act}");
    // The AI has to be able to find out which names there are.
    assert!(
        act["description"]
            .as_str()
            .unwrap()
            .contains("nisse-screen password list"),
        "{act}"
    );
    tool(&mut server, "act", json!({ "kind": "password", "name": "login" }));
    let sent = acts(&seen);
    assert_eq!(sent[0].kind, ActKind::Password);
    assert_eq!(sent[0].name.as_deref(), Some("login"));
}
