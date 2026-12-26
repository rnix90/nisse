// SPDX-License-Identifier: GPL-2.0-or-later
//! What a model makes of a window for the Schedule box (N-940i): for work on the question in `schedule.rs`, whose tests cannot say how good an answer is.
//!
//!     cargo run -p nisse-daemon --example schedule_probe -- http://127.0.0.1:11434 qwen3-vl:2b-instruct 2026-12-25 [--hidden "A title"]... week.txt week.png ...
//!
//! A .png is read as a picture, any other file as a window's text; the date is the day it is meant to be. Prints what the box would get.
use std::io::Write;
use std::process::{Command, Stdio};
use std::time::Instant;

use nisse_daemon::local_time::{date_of, to_ms};
use nisse_daemon::schedule::{parse, prompt, relevant};
use nisse_inbox::schedule::When;

fn ask(url: &str, model: &str, prompt: &str, png: Option<&[u8]>) -> Option<String> {
    let mut message = serde_json::json!({ "role": "user", "content": prompt });
    if let Some(png) = png {
        let mut base64 = Command::new("base64").arg("-w0").stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().ok()?;
        base64.stdin.take()?.write_all(png).ok()?;
        message["images"] = serde_json::json!([String::from_utf8(base64.wait_with_output().ok()?.stdout).ok()?]);
    }
    let body = serde_json::json!({ "model": model, "stream": false, "messages": [message], "options": { "temperature": 0, "num_ctx": 8192, "num_predict": 1500 } });
    let mut curl = Command::new("curl").args(["-s", "-m", "600", "-d", "@-", &format!("{url}/api/chat")]).stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().ok()?;
    curl.stdin.take()?.write_all(body.to_string().as_bytes()).ok()?;
    let answer: serde_json::Value = serde_json::from_slice(&curl.wait_with_output().ok()?.stdout).ok()?;
    answer["message"]["content"].as_str().map(str::to_string)
}

fn main() {
    let mut args = std::env::args().skip(1);
    let (Some(url), Some(model), Some(day)) = (args.next(), args.next(), args.next()) else {
        eprintln!("usage: schedule_probe URL MODEL YYYY-MM-DD [--hidden TITLE]... FILE...");
        std::process::exit(64);
    };
    let now = to_ms(&day, 9, 0).expect("the day is a date like 2026-12-25");
    let mut hidden = Vec::new();
    while let Some(arg) = args.next() {
        if arg == "--hidden" {
            hidden.extend(args.next());
            continue;
        }
        let bytes = std::fs::read(&arg).expect(&arg);
        let start = Instant::now();
        let (answer, found) = if arg.ends_with(".png") {
            let answer = ask(&url, &model, &prompt("Browser", now, &hidden, None), Some(&bytes)).unwrap_or_default();
            let found = parse(&answer, "probe", "Browser", now, None);
            (answer, found)
        } else {
            let lines = relevant(&String::from_utf8_lossy(&bytes), now);
            let answer = if lines.is_empty() { "(nothing to ask about)".into() } else { ask(&url, &model, &prompt("Mail", now, &hidden, Some(&lines)), None).unwrap_or_default() };
            let found = parse(&answer, "probe", "Mail", now, Some(&lines));
            (answer, found)
        };
        println!("== {model} {arg} {:.1} s, {} listed, {} believed", start.elapsed().as_secs_f32(), answer.matches("\"title\"").count(), found.len());
        for c in found {
            let when = match c.when {
                When::Time { start_ms, end_ms } => format!("{} {} - {}", date_of(start_ms), nisse_daemon::local_time::clock_of(start_ms), if end_ms > 0 { nisse_daemon::local_time::clock_of(end_ms) } else { "?".into() }),
                When::Days { first, last } => format!("{first} to {last}, all day"),
            };
            println!("   {when} | {}{}", c.title, if c.recurring { " | repeats" } else { "" });
        }
        if std::env::var_os("SHOW").is_some() {
            println!("{answer}");
        }
    }
}
