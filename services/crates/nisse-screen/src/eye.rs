// SPDX-License-Identifier: GPL-2.0-or-later
//! The eye: a vision model behind Ollama that describes a picture of the screen and finds things on it (N-621). It is
//! asked from the tool server, which runs as the person: the root service never fetches an address out of their file.
//! The request goes through `curl`, which uses the system's certificates and needs no HTTP library here.

use std::io::Write;
use std::net::IpAddr;
use std::path::PathBuf;
use std::process::{Command, Stdio};

use base64::engine::general_purpose::STANDARD;
use base64::Engine;
use serde_json::{json, Value};

/// Long enough to load the model on the first request and to answer on a computer without a graphics card the model can
/// use (the shipped model: about 80 s for a new screen on eight cores).
const MAX_SECONDS: u32 = 300;
/// Room for a model that thinks before it answers: the thinking counts against this.
const ANSWER_TOKENS: u32 = 4000;

const DESCRIBE_PROMPT: &str =
    "Describe what is on this screen in two short sentences. Name the application, any dialog \
                               or form, and any visible error or message.";

/// Where something was found, in the pixels of the picture that was sent.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Located {
    pub x: i32,
    pub y: i32,
    /// Left, top, right, bottom.
    pub bbox: (i32, i32, i32, i32),
}

/// The difference matters to the caller: one eye cannot be asked, the other looked and saw no such thing.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum LocateError {
    Unavailable(String),
    NotFound(String),
}

/// Removes `<think>...</think>`; an unclosed block drops the rest, and a close without an open drops what precedes it.
fn strip_think(text: &str) -> String {
    let mut rest = text;
    if let Some(close) = rest.find("</think>") {
        if rest.find("<think>").is_none_or(|open| close < open) {
            rest = &rest[close + "</think>".len()..];
        }
    }
    let mut out = String::new();
    while let Some(start) = rest.find("<think>") {
        out.push_str(&rest[..start]);
        match rest[start..].find("</think>") {
            Some(end) => rest = &rest[start + end + "</think>".len()..],
            None => return out,
        }
    }
    out.push_str(rest);
    out
}

/// The four numbers of an answer that is only coordinates. Prose that merely contains numbers is not an answer.
fn four_numbers(text: &str) -> Option<[f64; 4]> {
    let mut clean = strip_think(text).trim().to_string();
    if let Some(rest) = clean.strip_prefix("```") {
        let rest = rest.trim_start_matches(|c: char| c.is_ascii_alphabetic());
        clean = rest.trim_end().trim_end_matches("```").to_string();
    }
    let clean = clean.replace("bbox_2d", "");
    if !clean
        .chars()
        .all(|c| c.is_ascii_digit() || c.is_whitespace() || ",.-[](){}\":=xy".contains(c))
    {
        return None;
    }
    let numbers: Vec<f64> = clean
        .split(|c: char| !(c.is_ascii_digit() || c == '.' || c == '-'))
        .map(|n| n.trim_matches('.'))
        .filter(|n| !n.is_empty())
        .map(|n| n.parse().ok())
        .collect::<Option<_>>()?;
    numbers.try_into().ok()
}

/// A box `[x1, y1, x2, y2]` on a 0 to 1000 grid, as pixels of a `w` by `h` picture. Inverted, empty or outside boxes
/// are refused, and so is one over half the picture: too vague to click.
pub fn parse_box(text: &str, w: u32, h: u32) -> Option<(i32, i32, i32, i32)> {
    let b = four_numbers(text)?;
    if b.iter().any(|v| !(0.0..=1000.0).contains(v)) || w == 0 || h == 0 || b[2] <= b[0] || b[3] <= b[1] {
        return None;
    }
    let to = |v: f64, size: u32| ((v / 1000.0) * f64::from(size)).round().min(f64::from(size) - 1.0) as i32;
    let (x1, y1, x2, y2) = (to(b[0], w), to(b[1], h), to(b[2], w), to(b[3], h));
    let area = i64::from(x2 - x1) * i64::from(y2 - y1);
    (area * 2 <= i64::from(w) * i64::from(h)).then_some((x1, y1, x2, y2))
}

/// nisse's own model server. It is checked for before and after each question (Bert, 2026-12-05): its port is one any
/// program on this computer can take while the service is down, and who takes it would speak for the screen.
#[derive(Debug, Clone)]
pub struct Own {
    pub port: u16,
    /// The service's account; None when there is no such account.
    pub owner: Option<u32>,
    /// Present once nisse has put its model server on this computer.
    pub mark: PathBuf,
}

impl Own {
    /// As nisse's packages set it up (nisse-ollama.service, nisse-fetch-ollama).
    pub fn system() -> Own {
        Own {
            port: 11434,
            owner: std::fs::read_to_string("/etc/passwd")
                .ok()
                .and_then(|accounts| uid_of(&accounts, "nisse-ollama")),
            mark: "/opt/ollama/.nisse-version".into(),
        }
    }

    /// Whether `url` means nisse's own server: it is installed, and the address is its port on this computer.
    fn is_meant_by(&self, url: &str) -> bool {
        // not knowing counts as installed
        if matches!(self.mark.metadata(), Err(e) if e.kind() == std::io::ErrorKind::NotFound) {
            return false;
        }
        let rest = url.split_once("://").map_or(url, |(_, rest)| rest);
        let address = rest.split(['/', '?', '#']).next().unwrap_or_default();
        let Some((host, port)) = address.rsplit_once(':') else {
            return false;
        };
        let host = host.trim_start_matches('[').trim_end_matches(']');
        let Ok(port) = port.parse::<u16>() else {
            return false;
        };
        if port != self.port {
            return false;
        }
        // review N-812d: 127.1, the mapped form, "localhost.", the computer's own name and its addresses reach the port too, so
        // the name is looked up and every address it gives is judged
        let here = |ip: IpAddr| {
            let ip = match ip {
                IpAddr::V6(v6) => v6.to_ipv4_mapped().map_or(IpAddr::V6(v6), IpAddr::V4),
                v4 => v4,
            };
            // an address of this computer is one a socket can be bound to
            ip.is_loopback() || ip.is_unspecified() || std::net::UdpSocket::bind((ip, 0)).is_ok()
        };
        if host.eq_ignore_ascii_case("localhost") {
            return true;
        }
        match host.parse::<IpAddr>() {
            Ok(ip) => here(ip),
            Err(_) => std::net::ToSocketAddrs::to_socket_addrs(&(host, port))
                .is_ok_and(|mut found| found.any(|address| here(address.ip()))),
        }
    }

    /// Whether the service's account is the one listening. The kernel's table says whose each socket is, to anyone.
    fn held(&self) -> Result<(), String> {
        let table = std::fs::read_to_string("/proc/net/tcp")
            .map_err(|_| "who answers for nisse's local model cannot be seen")?;
        // 127.0.0.1 as the table writes it; state 0A is listening
        let address = format!("0100007F:{:04X}", self.port);
        let owners: Vec<Option<u32>> = table
            .lines()
            .map(|line| line.split_whitespace().collect::<Vec<_>>())
            .filter(|field| field.len() > 7 && field[1] == address && field[3] == "0A")
            .map(|field| field[7].parse().ok())
            .collect();
        if owners.is_empty() {
            // an address for every interface takes this computer's own too
            let any = format!(":{:04X}", self.port);
            let taken = table.lines().any(|line| {
                let field: Vec<_> = line.split_whitespace().collect();
                field.len() > 3 && field[1].ends_with(&any) && field[3] == "0A"
            });
            return Err(if taken {
                IMPOSTOR.into()
            } else {
                "nisse's local model is not running".into()
            });
        }
        match self.owner {
            Some(owner) if owners.iter().all(|o| *o == Some(owner)) => Ok(()),
            _ => Err(IMPOSTOR.into()),
        }
    }
}

const IMPOSTOR: &str = "another program is answering for nisse's local model";

/// The number of `name` in the text of /etc/passwd.
fn uid_of(accounts: &str, name: &str) -> Option<u32> {
    accounts.lines().find_map(|line| {
        let mut field = line.split(':');
        (field.next() == Some(name)).then(|| field.nth(1)?.parse().ok())?
    })
}

#[derive(Debug, Clone)]
pub struct OllamaEye {
    url: String,
    model: String,
    own: Own,
}

impl OllamaEye {
    pub fn new(url: String, model: String) -> OllamaEye {
        let own = Own::system();
        OllamaEye { url, model, own }
    }

    /// The same eye, with nisse's own server described as given.
    pub fn holding(mut self, own: Own) -> OllamaEye {
        self.own = own;
        self
    }

    fn chat(&self, prompt: &str, png: &[u8]) -> Result<String, String> {
        self.chat_within(prompt, png, 8192, ANSWER_TOKENS, MAX_SECONDS)
    }

    fn chat_within(&self, prompt: &str, png: &[u8], context: u32, answer: u32, seconds: u32) -> Result<String, String> {
        let body = json!({
            "model": self.model,
            "stream": false,
            "think": false,
            "options": { "temperature": 0, "num_ctx": context, "num_predict": answer },
            "messages": [{ "role": "user", "content": prompt, "images": [STANDARD.encode(png)] }],
        })
        .to_string();
        // nisse's own server is asked where it listens, whatever name was used for this computer
        let own = self.own.is_meant_by(&self.url);
        let url = if own {
            self.own.held()?;
            format!("http://127.0.0.1:{}", self.own.port)
        } else {
            self.url.trim_end_matches('/').to_string()
        };
        let (status, reply) = post(&format!("{url}/api/chat"), body.as_bytes(), seconds)?;
        if own {
            // an answer made while the port changed hands is nobody's to trust
            self.own.held()?;
        }
        let reply: Value = serde_json::from_str(&reply).unwrap_or(Value::Null);
        if let Some(error) = reply["error"].as_str() {
            return Err(error.to_string());
        }
        if status != "200" {
            return Err(format!("it answered {status}"));
        }
        let said = reply["message"]["content"]
            .as_str()
            .ok_or("its answer makes no sense")?;
        let said = strip_think(said).trim().to_string();
        if said.is_empty() {
            return Err("it said nothing".into());
        }
        Ok(said)
    }

    /// A question about a window's picture that nobody is waiting for (the watcher's). It has the context size of the questions about text (`local_chat`): with another one Ollama
    /// loads the model anew at every change between them, a minute and a half on a small computer. And it may take its time.
    pub fn ask(&self, prompt: &str, png: &[u8]) -> Result<String, String> {
        self.chat_within(prompt, png, 4096, 1500, 600)
    }

    pub fn describe(&self, png: &[u8]) -> Result<String, String> {
        self.chat(DESCRIBE_PROMPT, png)
    }

    pub fn locate(&self, png: &[u8], w: u32, h: u32, what: &str) -> Result<Located, LocateError> {
        let what: String = what
            .chars()
            .filter(|c| !c.is_control())
            .take(200)
            .collect::<String>()
            .replace('"', "'");
        let prompt = format!(
            "Locate this on the screen: {what}. If it is not visible, reply: none. Otherwise output only its bounding \
             box as [x1, y1, x2, y2] with coordinates relative to the image on a 0-1000 scale."
        );
        let said = self.chat(&prompt, png).map_err(LocateError::Unavailable)?;
        let bbox @ (x1, y1, x2, y2) = parse_box(&said, w, h).ok_or_else(|| LocateError::NotFound(said.clone()))?;
        Ok(Located {
            x: (x1 + x2 + 1) / 2,
            y: (y1 + y2 + 1) / 2,
            bbox,
        })
    }
}

/// The status and the reply of a POST. No redirects are followed: the picture goes to the address given or nowhere.
fn post(url: &str, body: &[u8], seconds: u32) -> Result<(String, String), String> {
    let mut child = Command::new("curl")
        // -q first: the person's .curlrc does not apply
        .args(["-q", "--silent", "--show-error", "--proto", "=http,https"])
        .args(["--connect-timeout", "5", "--max-time", &seconds.to_string()])
        .args(["--noproxy", "localhost,127.0.0.1,::1"])
        .args(["--header", "Content-Type: application/json", "--header", "Expect:"])
        .args(["--data-binary", "@-", "--write-out", "\n%{http_code}"])
        .arg("--")
        .arg(url)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|e| format!("curl cannot be run: {e}"))?;
    if let Some(mut input) = child.stdin.take() {
        // A curl that gave up before reading says why below.
        let _ = input.write_all(body);
    }
    let output = child.wait_with_output().map_err(|e| format!("curl failed: {e}"))?;
    if !output.status.success() {
        let why = String::from_utf8_lossy(&output.stderr);
        return Err(why.lines().next().unwrap_or("it cannot be reached").to_string());
    }
    let all = String::from_utf8_lossy(&output.stdout);
    let (reply, status) = all.rsplit_once('\n').ok_or("its answer makes no sense")?;
    Ok((status.to_string(), reply.to_string()))
}
