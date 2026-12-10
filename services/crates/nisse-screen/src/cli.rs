// SPDX-License-Identifier: GPL-2.0-or-later
//! The command line. Its errors never repeat an argument: someone may have put a password where it does not belong.

use crate::proto::*;

pub const USAGE: &str = "usage: nisse-screen observe [--region X,Y,W,H]
       nisse-screen read NAME
       nisse-screen act KIND [X Y [X2 Y2]] [--key CHORD] [--dx N] [--dy N] [--mod ctrl|shift|alt] [--text-stdin]
         KIND: click double_click right_click move type key scroll drag wait_settled
         Text to type comes from standard input, with --text-stdin. A saved password is typed by the AI's screen tools only.
       nisse-screen stop on|off
       nisse-screen ping";

#[derive(Debug, PartialEq)]
pub enum Command {
    /// Run the service (systemd does this).
    Serve,
    /// Print the keys of one layout of the running compositor (the service does this, as the screen's owner).
    KeyTable {
        group: u32,
    },
    Send {
        op: Op,
        text_from_stdin: bool,
    },
}

fn send(op: Op) -> Result<Command, String> {
    Ok(Command::Send {
        op,
        text_from_stdin: false,
    })
}

fn number(text: &str) -> Result<i32, String> {
    text.parse()
        .map_err(|_| "A position or amount must be a number.".to_string())
}

fn named<T: serde::de::DeserializeOwned>(name: &str, what: &str) -> Result<T, String> {
    serde_json::from_value(serde_json::Value::String(name.into())).map_err(|_| format!("Unknown {what}."))
}

fn region(text: &str) -> Result<Rect, String> {
    let parts: Vec<i32> = text.split(',').map(number).collect::<Result<_, _>>()?;
    match parts[..] {
        [x, y, w, h] => Ok(Rect { x, y, w, h }),
        _ => Err("A region is X,Y,W,H.".into()),
    }
}

fn act(args: &[String]) -> Result<Command, String> {
    let (kind, rest) = args.split_first().ok_or(USAGE)?;
    let mut act = ActArgs::new(named(kind, "action")?);
    let mut positions = Vec::new();
    let mut text_from_stdin = false;
    let mut rest = rest.iter();
    while let Some(argument) = rest.next() {
        let mut value = || rest.next().ok_or_else(|| "An option is missing its value.".to_string());
        match argument.as_str() {
            "--key" => act.key = Some(value()?.clone()),
            "--dx" => act.dx = Some(number(value()?)?),
            "--dy" => act.dy = Some(number(value()?)?),
            "--mod" => act.modifiers.push(named(value()?, "modifier")?),
            "--text-stdin" => text_from_stdin = true,
            "--name" => act.name = Some(value()?.clone()),
            option if option.starts_with("--") => return Err(USAGE.into()),
            position => positions.push(number(position)?),
        }
    }
    match positions[..] {
        [] => {}
        [x, y] => (act.x, act.y) = (Some(x), Some(y)),
        [x, y, x2, y2] => (act.x, act.y, act.x2, act.y2) = (Some(x), Some(y), Some(x2), Some(y2)),
        _ => return Err("Positions are X Y, or X Y X2 Y2.".into()),
    }
    if act.kind == ActKind::Press {
        // the service only allows a press; the screen tools then press it through the accessibility tree (N-612)
        return Err("A control is pressed by name through the AI's screen tools, not the command line.".into());
    }
    if act.kind == ActKind::Password {
        // only the screen tools check that a password field has the focus (N-812b); typed from here a saved password could land in
        // any text box, where the next picture shows it (review N-812d)
        return Err("A saved password is typed by name through the AI's screen tools, not the command line.".into());
    }
    if (act.kind == ActKind::Type) != text_from_stdin {
        return Err("Text to type comes from standard input: act type --text-stdin.".into());
    }
    Ok(Command::Send {
        op: Op::Act(act),
        text_from_stdin,
    })
}

pub fn parse(args: &[String]) -> Result<Command, String> {
    let (command, rest) = args.split_first().ok_or(USAGE)?;
    let words: Vec<&str> = rest.iter().map(String::as_str).collect();
    match (command.as_str(), words.as_slice()) {
        ("serve", []) => Ok(Command::Serve),
        ("key-table", [group]) => Ok(Command::KeyTable {
            group: group.parse().map_err(|_| USAGE.to_string())?,
        }),
        ("ping", []) => send(Op::Ping),
        ("observe", []) => send(Op::Observe { region: None }),
        ("observe", ["--region", text]) => send(Op::Observe {
            region: Some(region(text)?),
        }),
        ("read", [name]) => send(Op::Read { path: (*name).into() }),
        ("stop", ["on"]) => send(Op::Stop { engaged: true }),
        ("stop", ["off"]) => send(Op::Stop { engaged: false }),
        ("act", _) => act(rest),
        // N-706: saved passwords are nisse's secrets in the person's wallet; never repeat what was typed after the word
        ("password", _) => Err("Saved passwords are kept with nisse's other secrets now: Settings, under Secrets.".into()),
        _ => Err(USAGE.into()),
    }
}
