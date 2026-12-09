// SPDX-License-Identifier: GPL-2.0-or-later
//! The messages: one JSON object per line, a request with an `op` and an `id`, a response with the same `id`.

use serde::de::DeserializeOwned;
use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub struct Rect {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum ActKind {
    Click,
    DoubleClick,
    RightClick,
    Move,
    Type,
    Key,
    Scroll,
    Drag,
    WaitSettled,
    /// Types one of nisse's secrets and Return: the screen tools look the value up in the person's wallet by name and send
    /// it with the act (N-706).
    Password,
    /// Presses a control of the active window by its name (N-612): the service is asked first (the kill switch, the person,
    /// the audit); the screen tools then press it through the accessibility tree.
    Press,
}

impl ActKind {
    pub fn as_str(self) -> &'static str {
        match self {
            ActKind::Click => "click",
            ActKind::DoubleClick => "double_click",
            ActKind::RightClick => "right_click",
            ActKind::Move => "move",
            ActKind::Type => "type",
            ActKind::Key => "key",
            ActKind::Scroll => "scroll",
            ActKind::Drag => "drag",
            ActKind::WaitSettled => "wait_settled",
            ActKind::Password => "password",
            ActKind::Press => "press",
        }
    }
}

/// A secret's value on its way to be typed. `Debug` never shows it.
#[derive(Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(transparent)]
pub struct Secret(String);

impl Secret {
    pub fn new(value: impl Into<String>) -> Secret {
        Secret(value.into())
    }

    pub fn reveal(&self) -> &str {
        &self.0
    }
}

impl std::fmt::Debug for Secret {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str("<secret>")
    }
}

/// A key held during a pointer action.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum Modifier {
    Ctrl,
    Shift,
    Alt,
}

/// One action. Positions are pixels of the last picture.
#[derive(Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct ActArgs {
    pub kind: ActKind,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub x: Option<i32>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub y: Option<i32>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub x2: Option<i32>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub y2: Option<i32>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub text: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub key: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub dx: Option<i32>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub dy: Option<i32>,
    /// Keys held during a pointer action; released afterwards whatever happened.
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub modifiers: Vec<Modifier>,
    /// Which secret, by name (what the audit records).
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub name: Option<String>,
    /// The secret's value, for a password act only: filled in from the person's wallet by the screen tools, never by the AI.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub secret: Option<Secret>,
    /// The name of the control a press act presses (N-612), as observe listed it.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub control: Option<String>,
}

impl ActArgs {
    pub fn new(kind: ActKind) -> ActArgs {
        ActArgs {
            kind,
            x: None,
            y: None,
            x2: None,
            y2: None,
            text: None,
            key: None,
            dx: None,
            dy: None,
            modifiers: vec![],
            name: None,
            secret: None,
            control: None,
        }
    }
}

/// Never prints the typed text (it may be a password): only its length.
impl std::fmt::Debug for ActArgs {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("ActArgs")
            .field("kind", &self.kind)
            .field("x", &self.x)
            .field("y", &self.y)
            .field("x2", &self.x2)
            .field("y2", &self.y2)
            .field(
                "text",
                &self.text.as_ref().map(|t| format!("<{} chars>", t.chars().count())),
            )
            .field("key", &self.key)
            .field("dx", &self.dx)
            .field("dy", &self.dy)
            .field("modifiers", &self.modifiers)
            // A value put where the name belongs is not printed either.
            .field(
                "name",
                &self
                    .name
                    .as_deref()
                    .map(|n| if nisse_secrets::valid_name(n).is_ok() { n } else { "<invalid>" }),
            )
            .field("secret", &self.secret.as_ref().map(|_| "<secret>"))
            .field("control", &self.control)
            .finish()
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(tag = "op", rename_all = "snake_case")]
pub enum Op {
    Ping,
    Observe {
        #[serde(default, skip_serializing_if = "Option::is_none")]
        region: Option<Rect>,
    },
    /// The bytes of a picture `observe` made for this caller.
    Read {
        path: String,
    },
    Act(ActArgs),
    /// The kill switch (N-215).
    Stop {
        engaged: bool,
    },
    /// Whether one of nisse's approval requests is waiting for an answer.
    Approvals {
        waiting: bool,
    },
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Request {
    pub id: u64,
    #[serde(flatten)]
    pub op: Op,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum ErrorKind {
    /// The screen is not the size the last picture had.
    Stale,
    Timeout,
    Invalid,
    NotAllowed,
    Stopped,
    PersonActive,
    ApprovalWaiting,
    /// The computer would not do it (a device or a capture failed).
    Failed,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct WireError {
    pub kind: ErrorKind,
    pub message: String,
}

impl WireError {
    pub fn new(kind: ErrorKind, message: impl Into<String>) -> WireError {
        WireError {
            kind,
            message: message.into(),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Response {
    pub id: u64,
    pub ok: bool,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub result: Option<serde_json::Value>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub error: Option<WireError>,
}

impl Response {
    pub fn ok_with(id: u64, value: serde_json::Value) -> Response {
        Response {
            id,
            ok: true,
            result: Some(value),
            error: None,
        }
    }

    pub fn err(id: u64, kind: ErrorKind, message: &str) -> Response {
        Response {
            id,
            ok: false,
            result: None,
            error: Some(WireError::new(kind, message)),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct ObserveResult {
    pub snapshot: u64,
    pub settled: bool,
    pub frame_change: f64,
    pub width: u32,
    pub height: u32,
    pub screenshot_path: String,
    /// The picture is almost all black: the display may be off, or the screen really is that dark.
    pub blank: bool,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct ActResult {
    pub resolved_x: i32,
    pub resolved_y: i32,
    pub settled: bool,
    pub frame_change: f64,
    /// The picture did not change.
    pub no_effect: bool,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub modifiers: Vec<Modifier>,
}

pub fn encode_line<T: Serialize>(value: &T) -> String {
    let mut line = serde_json::to_string(value).expect("serializable");
    line.push('\n');
    line
}

/// The error says where the line is wrong and never what was in it: it may hold typed text.
pub fn decode_line<T: DeserializeOwned>(line: &str) -> Result<T, String> {
    serde_json::from_str(line.trim()).map_err(|e| format!("bad line at column {} ({:?})", e.column(), e.classify()))
}
