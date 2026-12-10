// SPDX-License-Identifier: GPL-2.0-or-later
//! The AI's tools: a Model Context Protocol server on standard input and output, one JSON message per line, in front of
//! the screen service. It shrinks large screens to what a model takes in and maps positions back.

use base64::engine::general_purpose::STANDARD;
use base64::Engine;
use nisse_config::{Backend, Eye, EyeSetting};
use serde_json::{json, Value};

use crate::eye::{LocateError, OllamaEye};
use crate::frame::{crop, png_decode, png_encode, shrink, Frame};
use crate::proto::{ActArgs, ActKind, ActResult, ErrorKind, ObserveResult, Op, Rect, Secret, WireError};

/// The name the server gives itself. (Claude Code names its tools after the plugin that starts it:
/// `mcp__plugin_nisse_screen__observe` and so on.)
pub const NAME: &str = "nisse-screen";
/// The longest edge of a picture handed to the model.
pub const MAX_EDGE: u32 = 1568;
const PROTOCOL: &str = "2025-06-18";

/// The screen service, as the tools see it.
pub trait Screen {
    fn call(&mut self, op: Op) -> Result<Value, WireError>;
}

/// Where the last picture lies on the screen: its corner, and how many screen pixels each of its pixels covers.
#[derive(Debug, Clone, Copy)]
struct View {
    x: i64,
    y: i64,
    screen: (i64, i64),
    picture: (i64, i64),
}

impl View {
    fn point(&self, x: i32, y: i32) -> (i32, i32) {
        let along = |at: i32, off: i64, screen: i64, picture: i64| (off + i64::from(at) * screen / picture) as i32;
        (
            along(x, self.x, self.screen.0, self.picture.0),
            along(y, self.y, self.screen.1, self.picture.1),
        )
    }

    fn rect(&self, r: Rect) -> Rect {
        let (x, y) = self.point(r.x, r.y);
        let span = |len: i32, screen: i64, picture: i64| (i64::from(len) * screen / picture).max(1) as i32;
        Rect {
            x,
            y,
            w: span(r.w, self.screen.0, self.picture.0),
            h: span(r.h, self.screen.1, self.picture.1),
        }
    }
}

/// Who looks at the screen, asked again at every call so that a change applies at once. An error shows nothing.
pub type Eyes = Box<dyn FnMut() -> Result<EyeSetting, String>>;

/// Room left around what was located, and the smallest crop, in pixels.
const AROUND: i32 = 60;
const LEAST: (i32, i32) = (320, 160);

/// Looks one of nisse's secrets up by name, in the person's wallet (N-706).
pub type Secrets = Box<dyn FnMut(&str) -> Result<String, String>>;

fn wallet() -> Secrets {
    Box::new(|name: &str| {
        nisse_secrets::lookup(&mut nisse_mcp_core::SystemRunner, name).map(|v| String::from_utf8_lossy(&v).into_owned())
    })
}

/// The accessibility tree of the person's session (N-612): list the active window's controls, or press one by its name.
pub enum Controls {
    List,
    /// The role of the control that has the keyboard focus (N-812b): "password text" for a password field, empty when the
    /// tree shows none.
    Focus,
    /// The active window as "application name, a tab, the window's title" (N-812a), empty when the tree shows none.
    Window,
    Press(String),
}

/// Whether a [`Controls::Window`] answer is the password box polkit puts up for the daemon's confirmation (N-812a): the polkit
/// agent's own application name, or the title KDE's agent gives its box. That box is the person's to answer.
pub fn is_confirmation_box(window: &str) -> bool {
    let window = window.to_lowercase();
    window.contains("polkit") || window.contains("authentication required")
}

/// Answers a [`Controls`] call: the list as lines of "role: name", or what was pressed, in words.
pub type ControlsFn = Box<dyn FnMut(&Controls) -> Result<String, String>>;

fn accessibility() -> ControlsFn {
    Box::new(|call: &Controls| {
        let (mode, name) = match call {
            Controls::List => ("list", String::new()),
            Controls::Focus => ("focus", String::new()),
            Controls::Window => ("window", String::new()),
            Controls::Press(name) => ("press", name.clone()),
        };
        let out = std::process::Command::new("python3")
            .args(["-c", crate::atspi::HELPER, mode, &name])
            .stdin(std::process::Stdio::null())
            .output()
            .map_err(|e| format!("The accessibility helper could not be started ({e})."))?;
        let said = String::from_utf8_lossy(&out.stdout).trim().to_string();
        if out.status.success() {
            Ok(said)
        } else if said.is_empty() {
            Err("The accessibility tree could not be read.".into())
        } else {
            Err(said)
        }
    })
}

pub struct Mcp<S: Screen> {
    screen: S,
    eyes: Eyes,
    view: Option<View>,
    secrets: Secrets,
    controls: ControlsFn,
}

fn observe_first() -> WireError {
    WireError::new(ErrorKind::Invalid, "Observe first, so there is a picture to point at.")
}

/// Never the parser's own message: it can quote what was to be typed.
fn bad_arguments() -> WireError {
    WireError::new(ErrorKind::Invalid, "The arguments do not make sense.")
}

fn failed(what: impl Into<String>) -> WireError {
    WireError::new(ErrorKind::Failed, what)
}

fn text(content: impl Into<String>) -> Value {
    json!({ "type": "text", "text": content.into() })
}

/// The eye model, for a backend that is one. Its fallback is never followed.
fn eye(backend: &Backend) -> OllamaEye {
    OllamaEye::new(
        backend.base_url.clone().unwrap_or_default(),
        backend.model.clone().unwrap_or_default(),
    )
}

fn no_answer(error: &str) -> WireError {
    failed(format!("The eye did not answer ({error})."))
}

fn tools(model_eye: bool) -> Value {
    let region = json!({
        "type": "object",
        "description": "A part of the last picture.",
        "properties": { "x": { "type": "integer" }, "y": { "type": "integer" },
                        "w": { "type": "integer" }, "h": { "type": "integer" } },
        "required": ["x", "y", "w", "h"]
    });
    let mut list = json!([
        {
            "name": "observe",
            "description": "Wait for the screen to stop changing, then return a picture of the whole screen. This is \
                            the screen of the person's own computer.",
            "inputSchema": { "type": "object", "properties": {} }
        },
        {
            "name": "look",
            "description": "Return a picture of the screen, or of one region of the last picture to read it more \
                            closely.",
            "inputSchema": { "type": "object", "properties": { "region": region } }
        },
        {
            "name": "act",
            "description": "Use the mouse or keyboard: click, double_click, right_click, move, type, key, scroll, \
                            drag, wait_settled, password or press. Positions are pixels of the last picture. password types a \
                            saved password, one of nisse's secrets, by name, where the cursor is and presses Return; \
                            list_secrets shows the names under nisse, and you never see the value. press presses a \
                            control of the active window by the name observe listed (control); prefer it to a click \
                            when the control is listed. Before you click or press anything that would Send, Buy or Delete, \
                            ask the person and wait for their answer.",
            "inputSchema": {
                "type": "object",
                "properties": {
                    "kind": { "type": "string", "enum": ["click", "double_click", "right_click", "move", "type",
                                                          "key", "scroll", "drag", "wait_settled", "password", "press"] },
                    "control": { "type": "string", "description": "The name of a control to press, as observe listed it." },
                    "name": { "type": "string", "description": "The secret to type, by name." },
                    "x": { "type": "integer" }, "y": { "type": "integer" },
                    "x2": { "type": "integer", "description": "Where a drag ends." }, "y2": { "type": "integer" },
                    "text": { "type": "string", "description": "What to type." },
                    "key": { "type": "string", "description": "A key or chord, such as Return or ctrl+l." },
                    "dx": { "type": "integer" }, "dy": { "type": "integer", "description": "Scroll steps." },
                    "modifiers": { "type": "array", "items": { "type": "string", "enum": ["ctrl", "shift", "alt"] },
                                   "description": "Keys held during a pointer action." }
                },
                "required": ["kind"]
            }
        }
    ]);
    if model_eye {
        list[0]["description"] = json!(
            "Wait for the screen to stop changing, then describe it in words: a local model, the eye, does the \
             seeing. This is the screen of the person's own computer."
        );
        if let Some(list) = list.as_array_mut() {
            list.push(json!({
                "name": "locate",
                "description": "Ask the eye for the position of one thing on the screen, such as \"the Next button\". \
                                Returns a position to give to act.",
                "inputSchema": {
                    "type": "object",
                    "properties": { "what": { "type": "string" } },
                    "required": ["what"]
                }
            }));
        }
    }
    list
}

impl<S: Screen> Mcp<S> {
    pub fn new(screen: S, eyes: Eyes) -> Mcp<S> {
        Mcp {
            screen,
            eyes,
            view: None,
            secrets: wallet(),
            controls: accessibility(),
        }
    }

    /// Where the controls come from (tests use a stand-in for the accessibility tree).
    pub fn with_controls(mut self, controls: ControlsFn) -> Mcp<S> {
        self.controls = controls;
        self
    }

    /// Where a password act's value comes from (tests use a stand-in for the wallet).
    pub fn with_secrets(mut self, secrets: Secrets) -> Mcp<S> {
        self.secrets = secrets;
        self
    }

    /// One incoming line; None when nothing is to be answered (a notification).
    pub fn handle(&mut self, line: &str) -> Option<String> {
        let Ok(message) = serde_json::from_str::<Value>(line) else {
            return Some(error(Value::Null, -32700, "The line is not JSON."));
        };
        let id = message.get("id")?.clone();
        let params = &message["params"];
        let result = match message["method"].as_str().unwrap_or_default() {
            "initialize" => json!({
                "protocolVersion": params["protocolVersion"].as_str().unwrap_or(PROTOCOL),
                "capabilities": { "tools": {} },
                "serverInfo": { "name": NAME, "version": env!("CARGO_PKG_VERSION") }
            }),
            "ping" => json!({}),
            "tools/list" => {
                let model = matches!((self.eyes)(), Ok(EyeSetting { eye: Eye::Model(_), .. }));
                json!({ "tools": tools(model) })
            }
            "tools/call" => {
                let (content, is_error) = match self.tool(params["name"].as_str(), &params["arguments"]) {
                    Ok(content) => (content, false),
                    Err(e) => {
                        let kind = serde_json::to_value(e.kind).unwrap_or_default();
                        (
                            vec![text(format!("{}: {}", kind.as_str().unwrap_or("failed"), e.message))],
                            true,
                        )
                    }
                };
                json!({ "content": content, "isError": is_error })
            }
            _ => return Some(error(id, -32601, "No such method.")),
        };
        Some(json!({ "jsonrpc": "2.0", "id": id, "result": result }).to_string())
    }

    fn tool(&mut self, name: Option<&str>, arguments: &Value) -> Result<Vec<Value>, WireError> {
        match name {
            Some("observe") => {
                let mut out = match self.setting()? {
                    EyeSetting { eye: Eye::Claude, .. } => self.picture(None)?,
                    EyeSetting {
                        eye: Eye::Model(backend),
                        pictures,
                    } => self.describe(&backend, pictures)?,
                };
                out.extend(self.controls_text());
                Ok(out)
            }
            Some("look") => {
                let setting = self.setting()?;
                if matches!(setting.eye, Eye::Model(_)) && !setting.pictures {
                    return Err(WireError::new(
                        ErrorKind::NotAllowed,
                        "Pictures are not sent to Claude. Use observe or locate.",
                    ));
                }
                match arguments.get("region").filter(|r| !r.is_null()) {
                    Some(region) => {
                        let region: Rect = serde_json::from_value(region.clone()).map_err(|_| bad_arguments())?;
                        let view = self.view.ok_or_else(observe_first)?;
                        self.picture(Some(view.rect(region)))
                    }
                    None => self.picture(None),
                }
            }
            Some("locate") => match self.setting()? {
                EyeSetting { eye: Eye::Claude, .. } => Err(WireError::new(
                    ErrorKind::Invalid,
                    "There is no eye model here. Observe and look at the picture.",
                )),
                EyeSetting {
                    eye: Eye::Model(backend),
                    pictures,
                } => self.locate(&backend, pictures, arguments),
            },
            Some("act") => self.act(arguments),
            _ => Err(WireError::new(ErrorKind::Invalid, "There is no such tool.")),
        }
    }

    fn setting(&mut self) -> Result<EyeSetting, WireError> {
        (self.eyes)().map_err(|e| failed(format!("No picture was taken: the eye setting cannot be read ({e}).")))
    }

    fn describe(&mut self, backend: &Backend, pictures: bool) -> Result<Vec<Value>, WireError> {
        let (small, png, notes) = self.capture(None)?;
        let seen = eye(backend).describe(&png).map_err(|e| {
            let mut error = no_answer(&e);
            if pictures {
                error.message.push_str(" Use look to see the picture yourself.");
            }
            error
        })?;
        Ok(vec![text(format!("Screen {}x{}.{notes} {seen}", small.w, small.h))])
    }

    fn locate(&mut self, backend: &Backend, pictures: bool, arguments: &Value) -> Result<Vec<Value>, WireError> {
        let what = arguments["what"]
            .as_str()
            .filter(|w| !w.trim().is_empty())
            .ok_or_else(bad_arguments)?;
        let (small, png, notes) = self.capture(None)?;
        let found = eye(backend).locate(&png, small.w, small.h, what).map_err(|e| match e {
            LocateError::Unavailable(e) => no_answer(&e),
            LocateError::NotFound(_) => failed("The eye did not find that on the screen."),
        })?;
        let said = format!("At {}, {}.{notes}", found.x, found.y);
        if !pictures {
            return Ok(vec![text(said)]);
        }
        let (x1, y1, x2, y2) = found.bbox;
        let (w, h) = ((x2 - x1 + 2 * AROUND).max(LEAST.0), (y2 - y1 + 2 * AROUND).max(LEAST.1));
        let part = crop(
            &small,
            Rect {
                x: found.x - w / 2,
                y: found.y - h / 2,
                w,
                h,
            },
        );
        let part = png_encode(&part).map_err(|_| failed("The picture could not be written."))?;
        Ok(vec![
            text(format!("{said} The picture is the part around it, to check.")),
            image(&part),
        ])
    }

    fn picture(&mut self, region: Option<Rect>) -> Result<Vec<Value>, WireError> {
        let (small, png, notes) = self.capture(region)?;
        Ok(vec![
            text(format!("Picture {}x{}.{notes}", small.w, small.h)),
            image(&png),
        ])
    }

    /// The active window's controls by name, for act press (N-612); nothing when the tree shows none or cannot be read
    /// (pictures and clicks still work).
    fn controls_text(&mut self) -> Option<Value> {
        let list = (self.controls)(&Controls::List).ok()?;
        let mut said = String::from("Controls in the active window (act press with the name):");
        said.push('\n');
        said.push_str(&list);
        (!list.is_empty()).then(|| text(said))
    }

    /// Takes a picture, shrinks it to what a model takes in, and remembers where it lies so positions can be mapped
    /// back. Returns it, its PNG and what is worth saying about it.
    fn capture(&mut self, region: Option<Rect>) -> Result<(Frame, Vec<u8>, String), WireError> {
        let seen: ObserveResult = serde_json::from_value(self.screen.call(Op::Observe { region })?)
            .map_err(|_| failed("The screen service's answer makes no sense."))?;
        let read = self.screen.call(Op::Read {
            path: seen.screenshot_path.clone(),
        })?;
        let full = read["data_base64"]
            .as_str()
            .and_then(|data| STANDARD.decode(data).ok())
            .and_then(|bytes| png_decode(&bytes).ok())
            .ok_or_else(|| failed("The picture could not be read."))?;
        let small = shrink(&full, MAX_EDGE);
        let png = png_encode(&small).map_err(|_| failed("The picture could not be written."))?;
        let (x, y) = region.map_or((0, 0), |r| (r.x, r.y));
        self.view = Some(View {
            x: x.into(),
            y: y.into(),
            screen: (full.w.into(), full.h.into()),
            picture: (small.w.into(), small.h.into()),
        });
        let mut notes = String::new();
        if !seen.settled {
            notes.push_str(" The screen is still changing.");
        }
        if seen.blank {
            notes.push_str(" The picture is almost all black: the display may be off.");
        }
        Ok((small, png, notes))
    }

    fn act(&mut self, arguments: &Value) -> Result<Vec<Value>, WireError> {
        let mut args: ActArgs = serde_json::from_value(arguments.clone()).map_err(|_| bad_arguments())?;
        // a value only ever comes from the person's wallet, by name, never from the AI (N-706)
        args.secret = None;
        // The confirmation box the daemon asks polkit for is the person's to answer (N-812a): nothing is typed, pressed or clicked
        // while it is the active window. Waiting for the person is fine. Where the tree cannot say what the active window is (the
        // login and lock screens belong to no session) the act goes ahead, as it must there.
        if !matches!(args.kind, ActKind::WaitSettled | ActKind::Move) {
            if let Ok(window) = (self.controls)(&Controls::Window) {
                if is_confirmation_box(&window) {
                    let message = "A confirmation box is waiting for the person, so nothing was done. Wait for them to answer it.";
                    return Err(WireError::new(ErrorKind::Invalid, message));
                }
            }
        }
        if args.kind == ActKind::Press {
            // the screen service first (the kill switch, the person, the audit), then the press itself (N-612)
            let control = args.control.clone().unwrap_or_default();
            self.screen.call(Op::Act(args))?;
            let said = (self.controls)(&Controls::Press(control)).map_err(failed)?;
            return Ok(vec![text(said)]);
        }
        if args.kind == ActKind::Password {
            let name = args.name.clone().ok_or_else(|| failed("A password act needs the secret's name."))?;
            // Typed where the focus is not a password field, the value would show in the next picture (N-812b). Refused
            // when the tree names another control; where it cannot say (the login and lock screens belong to no session)
            // the act goes ahead, as it must there.
            if let Ok(role) = (self.controls)(&Controls::Focus) {
                let role = role.trim();
                if !role.is_empty() && role != "password text" {
                    let message = "The focus is not on a password field, so nothing was typed. Click the password field first.";
                    return Err(WireError::new(ErrorKind::Invalid, message));
                }
            }
            let value = (self.secrets)(&name).map_err(failed)?;
            args.secret = Some(Secret::new(value));
        }
        if args.x.is_some() || args.y.is_some() || args.x2.is_some() || args.y2.is_some() {
            let view = self.view.ok_or_else(observe_first)?;
            // A lone x or y is passed on as it is, mapped: the service says what is missing.
            let (x, y) = view.point(args.x.unwrap_or(0), args.y.unwrap_or(0));
            args.x = args.x.map(|_| x);
            args.y = args.y.map(|_| y);
            let (x2, y2) = view.point(args.x2.unwrap_or(0), args.y2.unwrap_or(0));
            args.x2 = args.x2.map(|_| x2);
            args.y2 = args.y2.map(|_| y2);
        }
        let done: ActResult = serde_json::from_value(self.screen.call(Op::Act(args))?)
            .map_err(|_| failed("The screen service's answer makes no sense."))?;
        let mut said = String::from("Done.");
        if done.no_effect {
            said.push_str(" The picture did not change.");
        }
        if !done.settled {
            said.push_str(" The screen is still changing.");
        }
        Ok(vec![text(said)])
    }
}

fn image(png: &[u8]) -> Value {
    json!({ "type": "image", "data": STANDARD.encode(png), "mimeType": "image/png" })
}

fn error(id: Value, code: i64, message: &str) -> String {
    json!({ "jsonrpc": "2.0", "id": id, "error": { "code": code, "message": message } }).to_string()
}
