// SPDX-License-Identifier: GPL-2.0-or-later
//! The AI's tools (MCP over standard input and output), against a fake screen service.

mod common;

use std::cell::RefCell;
use std::rc::Rc;

use base64::Engine;
use common::{dead_url, said, stand_in, StandIn};
use nisse_config::{Backend, BackendKind, Eye, EyeSetting};
use nisse_screen::frame::{png_decode, png_encode, shrink, Frame};
use nisse_screen::mcp::{Controls, Mcp, Screen, MAX_EDGE};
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
    // no accessibility tree in a test unless one asks for a stand-in (with_controls)
    let server = Mcp::new(fake, Box::new(|| Ok(claude()))).with_controls(Box::new(|_: &Controls| Ok(String::new())));
    (server, seen)
}

fn claude() -> EyeSetting {
    EyeSetting {
        eye: Eye::Claude,
        pictures: true,
    }
}

fn model_eye(url: &str, pictures: bool) -> EyeSetting {
    EyeSetting {
        eye: Eye::Model(Backend {
            name: "desk".into(),
            kind: BackendKind::Ollama,
            base_url: Some(url.to_string()),
            model: Some("seeing:8b".into()),
            fallback: Some("max".into()),
            tools: None, style: None,
        }),
        pictures,
    }
}

/// The setting as the test holds it.
type Held = Rc<RefCell<Result<EyeSetting, String>>>;

/// A screen whose eye setting the test can change between calls.
fn with_eye(size: (u32, u32), setting: Result<EyeSetting, String>) -> (Mcp<Fake>, Seen, Held) {
    let seen = Seen::default();
    let fake = Fake {
        size,
        shown: size,
        seen: Rc::clone(&seen),
        refuse: None,
    };
    let held = Rc::new(RefCell::new(setting));
    let read = Rc::clone(&held);
    (Mcp::new(fake, Box::new(move || read.borrow().clone())), seen, held)
}

/// A model that describes any picture and finds anything at the middle.
fn sees() -> StandIn {
    stand_in(|body| {
        if body["messages"][0]["content"].as_str().unwrap().starts_with("Locate") {
            said("[400, 450, 600, 550]")
        } else {
            said("A settings window.")
        }
    })
}

fn words(result: &Value) -> String {
    result["content"]
        .as_array()
        .unwrap()
        .iter()
        .filter_map(|c| c["text"].as_str())
        .collect::<Vec<_>>()
        .join(" ")
}

fn has_image(result: &Value) -> bool {
    result["content"]
        .as_array()
        .unwrap()
        .iter()
        .any(|c| c["type"] != "text")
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
    let mut server = Mcp::new(
        Fake {
            size: (10, 10),
            shown: (10, 10),
            seen,
            refuse: Some(ErrorKind::Stopped),
        },
        Box::new(|| Ok(claude())),
    );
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
fn the_act_tool_types_a_secret_from_the_wallet_by_name() {
    // N-706: the screen tools look the value up in the person's wallet (here a stand-in) and hand it over with the act
    let (server, seen) = mcp((1280, 800));
    let mut server = server.with_secrets(Box::new(|name: &str| {
        if name == "login" {
            Ok("Ab1".to_string())
        } else {
            Err(format!("There is no secret called {name}."))
        }
    }));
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
    assert!(act["inputSchema"]["properties"].get("secret").is_none(), "{act}");
    // The AI has to be able to find out which names there are.
    assert!(act["description"].as_str().unwrap().contains("list_secrets"), "{act}");
    let reply = tool(&mut server, "act", json!({ "kind": "password", "name": "login" }));
    assert!(!reply.to_string().contains("Ab1"), "{reply}");
    let sent = acts(&seen);
    assert_eq!(sent[0].kind, ActKind::Password);
    assert_eq!(sent[0].name.as_deref(), Some("login"));
    assert_eq!(sent[0].secret.as_ref().map(|s| s.reveal()), Some("Ab1"));

    // the AI cannot hand in a value of its own, on a password or anything else
    tool(&mut server, "act", json!({ "kind": "type", "text": "x", "secret": "zzz" }));
    assert!(acts(&seen)[1].secret.is_none());
    // a name the wallet does not have is an error, and nothing is sent
    let missing = tool(&mut server, "act", json!({ "kind": "password", "name": "nobody" }));
    assert_eq!(missing["isError"], true, "{missing}");
    assert!(missing.to_string().contains("nobody"), "{missing}");
    assert_eq!(acts(&seen).len(), 2);
}

// N-812b (second review I4): a saved password is typed only where the focus is a password field. Where the accessibility tree
// shows another control focused the value would appear in the next picture, so the act is refused before the wallet is read.
// Where the tree cannot be read (the login and lock screens belong to no session) the act goes ahead as before.
fn password_server(focus: Result<String, String>) -> (Mcp<Fake>, Seen, Rc<RefCell<u32>>) {
    let (server, seen) = mcp((1280, 800));
    let lookups = Rc::new(RefCell::new(0u32));
    let counted = Rc::clone(&lookups);
    let server = server
        .with_secrets(Box::new(move |_: &str| {
            *counted.borrow_mut() += 1;
            Ok("Ab1".to_string())
        }))
        .with_controls(Box::new(move |call: &Controls| match call {
            Controls::Focus => focus.clone(),
            _ => Ok(String::new()),
        }));
    (server, seen, lookups)
}

#[test]
fn a_password_is_not_typed_where_the_focus_is_not_a_password_field() {
    let (mut server, seen, lookups) = password_server(Ok("text".to_string()));
    let reply = tool(&mut server, "act", json!({ "kind": "password", "name": "login" }));
    assert_eq!(reply["isError"], true, "{reply}");
    assert!(words(&reply).contains("password field"), "{}", words(&reply));
    assert!(!reply.to_string().contains("Ab1"), "{reply}");
    assert_eq!(acts(&seen).len(), 0, "nothing reaches the screen service");
    assert_eq!(*lookups.borrow(), 0, "the wallet is not even read");
}

#[test]
fn a_password_is_typed_where_the_focus_is_a_password_field() {
    let (mut server, seen, _) = password_server(Ok("password text".to_string()));
    let reply = tool(&mut server, "act", json!({ "kind": "password", "name": "login" }));
    assert_ne!(reply["isError"], true, "{reply}");
    assert_eq!(acts(&seen)[0].kind, ActKind::Password);
}

#[test]
fn a_password_goes_ahead_where_the_accessibility_tree_cannot_say() {
    for focus in [Err("The accessibility tree could not be read.".to_string()), Ok(String::new())] {
        let (mut server, seen, _) = password_server(focus.clone());
        let reply = tool(&mut server, "act", json!({ "kind": "password", "name": "login" }));
        assert_ne!(reply["isError"], true, "{focus:?}: {reply}");
        assert_eq!(acts(&seen).len(), 1, "{focus:?}");
    }
}

// N-812a: the password box the daemon asks polkit for is the person's to answer. Whatever the AI would do to the screen
// (type, key, click, press) is refused while that box is the active window, before anything reaches the screen service.
// Where the tree cannot say what the active window is (the login and lock screens belong to no session) the act goes ahead.
fn window_server(window: Result<String, String>) -> (Mcp<Fake>, Seen) {
    let (server, seen) = mcp((1280, 800));
    let server = server.with_controls(Box::new(move |call: &Controls| match call {
        Controls::Window => window.clone(),
        _ => Ok(String::new()),
    }));
    (server, seen)
}

#[test]
fn nothing_is_done_to_the_confirmation_box() {
    for window in [
        "polkit-kde-authentication-agent-1	Authentication Required",
        "plasmashell	Authentication Required",
        "Polkit-GNOME-Authentication-Agent-1	Password",
    ] {
        for call in [
            json!({ "kind": "type", "text": "hunter2" }),
            json!({ "kind": "key", "key": "Return" }),
            json!({ "kind": "click", "x": 10, "y": 20 }),
            json!({ "kind": "press", "control": "OK" }),
            json!({ "kind": "password", "name": "login" }),
        ] {
            let (mut server, seen) = window_server(Ok(window.to_string()));
            tool(&mut server, "observe", json!({}));
            let before = acts(&seen).len();
            let reply = tool(&mut server, "act", call.clone());
            assert_eq!(reply["isError"], true, "{window}: {call}: {reply}");
            assert!(words(&reply).contains("confirmation"), "{}", words(&reply));
            assert_eq!(acts(&seen).len(), before, "{window}: {call}: nothing reaches the screen service");
        }
    }
}

#[test]
fn other_windows_and_an_unreadable_tree_do_not_stop_an_act() {
    for window in [Ok("org.kde.konsole	Konsole".to_string()), Ok(String::new()), Err("The accessibility tree could not be read.".to_string())] {
        let (mut server, seen) = window_server(window.clone());
        tool(&mut server, "observe", json!({}));
        let reply = tool(&mut server, "act", json!({ "kind": "key", "key": "Return" }));
        assert_ne!(reply["isError"], true, "{window:?}: {reply}");
        assert_eq!(acts(&seen).len(), 1, "{window:?}");
    }
}

// The eye (N-621).

fn listed(server: &mut Mcp<Fake>) -> Vec<String> {
    ask(server, "tools/list", json!({}))["result"]["tools"]
        .as_array()
        .unwrap()
        .iter()
        .map(|t| t["name"].as_str().unwrap().to_string())
        .collect()
}

#[test]
fn with_claude_as_the_eye_there_is_no_locate_and_no_model_is_asked() {
    let model = sees();
    let (mut server, _, _) = with_eye((1280, 800), Ok(claude()));
    assert_eq!(listed(&mut server), ["observe", "look", "act"]);
    assert!(has_image(&tool(&mut server, "observe", json!({}))));
    let refused = tool(&mut server, "locate", json!({ "what": "the Next button" }));
    assert_eq!(refused["isError"], true);
    assert!(model.seen.lock().unwrap().is_empty());
}

#[test]
fn with_a_model_as_the_eye_observe_is_words_and_locate_is_a_point_with_a_crop() {
    let model = sees();
    let (mut server, seen, _) = with_eye((1280, 800), Ok(model_eye(&model.url, true)));
    assert_eq!(listed(&mut server), ["observe", "look", "act", "locate"]);
    let observed = tool(&mut server, "observe", json!({}));
    assert_eq!(observed["isError"], false);
    assert!(!has_image(&observed));
    assert!(words(&observed).contains("A settings window.") && words(&observed).contains("1280x800"));
    // what observe saw can be pointed at
    tool(&mut server, "act", json!({ "kind": "click", "x": 10, "y": 20 }));
    assert_eq!((acts(&seen)[0].x, acts(&seen)[0].y), (Some(10), Some(20)));

    let located = tool(&mut server, "locate", json!({ "what": "the Next button" }));
    assert_eq!(located["isError"], false);
    assert!(words(&located).contains("640, 400"), "{}", words(&located));
    let crop = picture(&located);
    assert!(
        crop.w < 1280 && crop.h < 800 && crop.w >= 256 && crop.h >= 80,
        "{}x{}",
        crop.w,
        crop.h
    );
    // look still gives the picture itself
    assert_eq!(picture(&tool(&mut server, "look", json!({}))).w, 1280);
}

#[test]
fn a_located_point_is_in_the_pixels_act_takes_on_a_large_screen() {
    let model = sees();
    let (mut server, seen, _) = with_eye((3840, 2160), Ok(model_eye(&model.url, true)));
    let located = tool(&mut server, "locate", json!({ "what": "x" }));
    let said = words(&located);
    let at: Vec<i32> = said
        .split(|c: char| !c.is_ascii_digit())
        .filter_map(|n| n.parse().ok())
        .take(2)
        .collect();
    assert_eq!(at, [784, 441], "{said}");
    tool(&mut server, "act", json!({ "kind": "click", "x": at[0], "y": at[1] }));
    assert_eq!((acts(&seen)[0].x, acts(&seen)[0].y), (Some(1920), Some(1080)));
}

#[test]
fn with_pictures_off_no_reply_ever_holds_a_picture() {
    let model = sees();
    let (mut server, _, _) = with_eye((1280, 800), Ok(model_eye(&model.url, false)));
    for (name, arguments) in [
        ("observe", json!({})),
        ("locate", json!({ "what": "the Next button" })),
        ("look", json!({})),
        ("look", json!({ "region": { "x": 1, "y": 1, "w": 10, "h": 10 } })),
        ("act", json!({ "kind": "click", "x": 10, "y": 20 })),
        ("act", json!({ "kind": "wait_settled" })),
        ("act", json!({ "kind": "nonsense" })),
        ("locate", json!({})),
        ("nonsense", json!({})),
    ] {
        let result = tool(&mut server, name, arguments);
        assert!(!has_image(&result), "{name}: {result}");
        assert!(!words(&result).contains("/run/"), "{name}: {result}");
    }
    let looked = tool(&mut server, "look", json!({}));
    assert_eq!(looked["isError"], true);
    assert!(words(&looked).contains("not_allowed"), "{}", words(&looked));
    assert!(words(&tool(&mut server, "locate", json!({ "what": "x" }))).contains("640, 400"));
}

#[test]
fn an_eye_that_cannot_be_reached_never_falls_back_to_claude() {
    let away = dead_url();
    let (mut server, _, setting) = with_eye((1280, 800), Ok(model_eye(&away, false)));
    for name in ["observe", "locate", "look"] {
        let result = tool(&mut server, name, json!({ "what": "x" }));
        assert_eq!(result["isError"], true, "{name}");
        assert!(!has_image(&result), "{name}");
    }
    // with pictures allowed, observe says so and look still works
    *setting.borrow_mut() = Ok(model_eye(&away, true));
    let observed = tool(&mut server, "observe", json!({}));
    assert_eq!(observed["isError"], true);
    assert!(!has_image(&observed));
    assert!(words(&observed).contains("look"), "{}", words(&observed));
    assert!(has_image(&tool(&mut server, "look", json!({}))));
}

#[test]
fn the_setting_is_read_at_every_call_and_a_broken_one_shows_nothing() {
    let model = sees();
    let (mut server, seen, setting) = with_eye((1280, 800), Ok(claude()));
    assert!(has_image(&tool(&mut server, "look", json!({}))));
    *setting.borrow_mut() = Ok(model_eye(&model.url, false));
    assert_eq!(tool(&mut server, "look", json!({}))["isError"], true);
    *setting.borrow_mut() = Err("invalid config".into());
    let before = seen.borrow().len();
    for name in ["observe", "look", "locate"] {
        let result = tool(&mut server, name, json!({ "what": "x" }));
        assert_eq!(result["isError"], true, "{name}");
        assert!(!has_image(&result), "{name}");
        assert!(words(&result).contains("invalid config"), "{name}: {}", words(&result));
    }
    assert_eq!(seen.borrow().len(), before, "no picture is even taken");
}

// N-612: the controls of the active window by name. observe lists them; a press is put to the screen service first (the kill
// switch, the person at the keyboard, the audit) and only on its yes pressed through the accessibility tree.
fn with_controls(server: Mcp<Fake>, pressed: Rc<RefCell<Vec<String>>>) -> Mcp<Fake> {
    server.with_controls(Box::new(move |call: &Controls| match call {
        Controls::List => Ok("push button: Yes\npush button: No".to_string()),
        Controls::Focus => Ok(String::new()),
        Controls::Window => Ok(String::new()),
        Controls::Press(name) => {
            pressed.borrow_mut().push(name.clone());
            if name == "Yes" {
                Ok("Pressed Yes.".to_string())
            } else {
                Err(format!("There is no control called {name} in the active window."))
            }
        }
    }))
}

#[test]
fn observe_lists_the_controls_by_name() {
    let (server, _seen) = mcp((1280, 800));
    let mut server = with_controls(server, Rc::default());
    let result = tool(&mut server, "observe", json!({}));
    let text = result.to_string();
    assert!(text.contains("push button: Yes") && text.contains("push button: No"), "{text}");
}

#[test]
fn a_press_asks_the_screen_service_first_then_presses_by_name() {
    let (server, seen) = mcp((1280, 800));
    let pressed: Rc<RefCell<Vec<String>>> = Rc::default();
    let mut server = with_controls(server, pressed.clone());
    let listed = ask(&mut server, "tools/list", json!({}))["result"].clone();
    let act = listed["tools"].as_array().unwrap().iter().find(|t| t["name"] == "act").unwrap().clone();
    assert!(act["inputSchema"]["properties"]["kind"]["enum"].as_array().unwrap().contains(&json!("press")), "{act}");
    assert!(act["inputSchema"]["properties"]["control"].is_object(), "{act}");
    let r = tool(&mut server, "act", json!({ "kind": "press", "control": "Yes" }));
    assert_ne!(r["isError"], true, "{r}");
    let sent = acts(&seen);
    assert_eq!(sent[0].kind, ActKind::Press);
    assert_eq!(sent[0].control.as_deref(), Some("Yes"));
    assert_eq!(*pressed.borrow(), ["Yes"]);
    // a control that is not there: an error in words
    let r = tool(&mut server, "act", json!({ "kind": "press", "control": "Maybe" }));
    assert_eq!(r["isError"], true, "{r}");
}

#[test]
fn a_press_the_screen_service_refuses_is_never_pressed() {
    let fake = Fake {
        size: (1280, 800),
        shown: (1280, 800),
        seen: Seen::default(),
        refuse: Some(ErrorKind::Stopped),
    };
    let pressed: Rc<RefCell<Vec<String>>> = Rc::default();
    let mut server = with_controls(Mcp::new(fake, Box::new(|| Ok(claude()))), pressed.clone());
    let r = tool(&mut server, "act", json!({ "kind": "press", "control": "Yes" }));
    assert_eq!(r["isError"], true, "{r}");
    assert!(pressed.borrow().is_empty(), "pressed although the service said no");
}
