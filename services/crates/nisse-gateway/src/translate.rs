// SPDX-License-Identifier: GPL-2.0-or-later
//! What Claude Code asks (Anthropic's Messages API) as what an OpenAI-style provider understands (Chat Completions), and the answer back again. No network here.
use serde_json::{json, Map, Value};

/// The words in a `content` that is text, or a list of blocks with text in it.
fn words(content: &Value) -> String {
    match content {
        Value::String(s) => s.clone(),
        Value::Array(blocks) => blocks.iter().filter_map(|b| b["text"].as_str()).collect::<Vec<_>>().join("\n"),
        _ => String::new(),
    }
}

/// An image block as Chat Completions wants it: always an address, a `data:` one for a picture that is sent along.
fn picture(block: &Value) -> Option<Value> {
    let source = &block["source"];
    let url = match source["type"].as_str()? {
        "base64" => format!("data:{};base64,{}", source["media_type"].as_str()?, source["data"].as_str()?),
        "url" => source["url"].as_str()?.to_string(),
        _ => return None,
    };
    Some(json!({ "type": "image_url", "image_url": { "url": url } }))
}

/// Text alone goes as plain text, which every provider takes; with pictures it is a list of parts.
fn content_of(parts: Vec<Value>) -> Value {
    if parts.iter().all(|p| p["type"] == "text") {
        json!(parts.iter().filter_map(|p| p["text"].as_str()).collect::<Vec<_>>().join("\n"))
    } else {
        Value::Array(parts)
    }
}

/// One message of the conversation; a message that carries results of tools becomes several.
fn message(m: &Value, out: &mut Vec<Value>) {
    let role = m["role"].as_str().unwrap_or("user");
    let Some(blocks) = m["content"].as_array() else {
        out.push(json!({ "role": role, "content": words(&m["content"]) }));
        return;
    };
    let mut parts = Vec::new();
    let mut calls = Vec::new();
    for b in blocks {
        match b["type"].as_str().unwrap_or("") {
            "text" => parts.push(json!({ "type": "text", "text": b["text"] })),
            "image" => parts.extend(picture(b)),
            "tool_use" => calls.push(json!({
                "id": b["id"],
                "type": "function",
                "function": { "name": b["name"], "arguments": b["input"].to_string() },
            })),
            "tool_result" => {
                let mut said = words(&b["content"]);
                if b["is_error"] == true {
                    said = format!("Error: {said}");
                }
                out.push(json!({ "role": "tool", "tool_call_id": b["tool_use_id"], "content": said }));
                // a tool message holds words only: a picture the tool gave follows as the person's
                parts.extend(b["content"].as_array().into_iter().flatten().filter(|c| c["type"] == "image").filter_map(picture));
            }
            // thinking belongs to the model that thought it, and the rest has no counterpart
            _ => {}
        }
    }
    if !calls.is_empty() {
        let said = if parts.is_empty() { Value::Null } else { content_of(parts) };
        out.push(json!({ "role": role, "content": said, "tool_calls": calls }));
    } else if !parts.is_empty() {
        out.push(json!({ "role": role, "content": content_of(parts) }));
    }
}

/// Claude Code's request for the provider's `model`: Claude Code also asks for smaller Claude models by name, and the provider has none of those.
pub fn request(ask: &Value, model: &str) -> Value {
    let mut messages = Vec::new();
    let system = words(&ask["system"]);
    if !system.is_empty() {
        messages.push(json!({ "role": "system", "content": system }));
    }
    for m in ask["messages"].as_array().into_iter().flatten() {
        message(m, &mut messages);
    }
    let mut out = Map::new();
    out.insert("model".into(), json!(model));
    out.insert("messages".into(), Value::Array(messages));
    for (theirs, ours) in [("max_tokens", "max_tokens"), ("temperature", "temperature"), ("top_p", "top_p"), ("stop_sequences", "stop")] {
        if !ask[theirs].is_null() {
            out.insert(ours.into(), ask[theirs].clone());
        }
    }
    // tools that Anthropic's own servers run have no schema and cannot run anywhere else
    let tools: Vec<Value> = ask["tools"]
        .as_array()
        .into_iter()
        .flatten()
        .filter(|t| t["input_schema"].is_object())
        .map(|t| json!({ "type": "function", "function": { "name": t["name"], "description": t["description"], "parameters": t["input_schema"] } }))
        .collect();
    if !tools.is_empty() {
        out.insert("tools".into(), Value::Array(tools));
        let choice = match ask["tool_choice"]["type"].as_str() {
            Some("any") => json!("required"),
            Some("none") => json!("none"),
            Some("tool") => json!({ "type": "function", "function": { "name": ask["tool_choice"]["name"] } }),
            _ => Value::Null,
        };
        if !choice.is_null() {
            out.insert("tool_choice".into(), choice);
        }
    }
    if ask["stream"] == true {
        out.insert("stream".into(), json!(true));
        out.insert("stream_options".into(), json!({ "include_usage": true }));
    }
    Value::Object(out)
}

fn usage(u: &Value) -> Value {
    let count = |v: &Value| v.as_u64().unwrap_or(0);
    let cached = count(&u["prompt_tokens_details"]["cached_tokens"]);
    json!({
        "input_tokens": count(&u["prompt_tokens"]).saturating_sub(cached),
        "cache_read_input_tokens": cached,
        "cache_creation_input_tokens": 0,
        "output_tokens": count(&u["completion_tokens"]),
    })
}

fn stop_reason(finish: Option<&str>, called: bool) -> &'static str {
    match finish {
        // some providers say "stop" after a call
        _ if called => "tool_use",
        Some("length") => "max_tokens",
        Some("content_filter") => "refusal",
        _ => "end_turn",
    }
}

/// A call of a tool, put together from its pieces.
#[derive(Debug, Default, Clone)]
struct Call {
    id: String,
    name: String,
    arguments: String,
}

impl Call {
    fn take(&mut self, piece: &Value) {
        if let Some(id) = piece["id"].as_str().filter(|i| !i.is_empty()) {
            self.id = id.to_string();
        }
        if let Some(name) = piece["function"]["name"].as_str().filter(|n| !n.is_empty()) {
            self.name = name.to_string();
        }
        match &piece["function"]["arguments"] {
            Value::String(s) => self.arguments.push_str(s),
            Value::Object(o) => self.arguments = Value::Object(o.clone()).to_string(),
            _ => {}
        }
    }

    fn id(&self, n: usize) -> String {
        if self.id.is_empty() {
            format!("call_{n}")
        } else {
            self.id.clone()
        }
    }

    /// The arguments as an object; a model that wrote something else is shown its own words, so it can see what went wrong.
    fn input(&self) -> Value {
        let text = self.arguments.trim();
        if text.is_empty() {
            return json!({});
        }
        serde_json::from_str::<Value>(text).ok().filter(Value::is_object).unwrap_or_else(|| json!({ "unreadable_arguments": text }))
    }
}

/// A whole answer that did not come as a stream.
pub fn answer(reply: &Value, asked_model: &str) -> Value {
    let choice = &reply["choices"][0];
    let mut content = Vec::new();
    let said = words(&choice["message"]["content"]);
    if !said.is_empty() {
        content.push(json!({ "type": "text", "text": said }));
    }
    let calls = choice["message"]["tool_calls"].as_array().cloned().unwrap_or_default();
    for (n, piece) in calls.iter().enumerate() {
        let mut call = Call::default();
        call.take(piece);
        content.push(json!({ "type": "tool_use", "id": call.id(n), "name": call.name, "input": call.input() }));
    }
    json!({
        "id": reply["id"].as_str().unwrap_or("msg_nisse"),
        "type": "message",
        "role": "assistant",
        "model": asked_model,
        "content": content,
        "stop_reason": stop_reason(choice["finish_reason"].as_str(), !calls.is_empty()),
        "stop_sequence": null,
        "usage": usage(&reply["usage"]),
    })
}

fn event(name: &str, mut data: Value) -> String {
    data["type"] = json!(name);
    format!("event: {name}\ndata: {data}\n\n")
}

/// Turns the provider's stream into Anthropic's, piece by piece. Words are passed on as they come; calls of tools are kept until the end, because a provider may send the
/// pieces of several at once and Anthropic's stream has room for one at a time.
#[derive(Default)]
pub struct Stream {
    text_open: bool,
    calls: Vec<Call>,
    finish: Option<String>,
    usage: Value,
    ended: bool,
}

impl Stream {
    pub fn start(asked_model: &str) -> String {
        event(
            "message_start",
            json!({ "message": {
                "id": "msg_nisse", "type": "message", "role": "assistant", "model": asked_model, "content": [],
                "stop_reason": null, "stop_sequence": null, "usage": usage(&Value::Null),
            } }),
        ) + &event("ping", json!({}))
    }

    /// One `data:` line of the provider's stream, without the `data:`.
    pub fn take(&mut self, data: &str) -> String {
        let Ok(piece) = serde_json::from_str::<Value>(data) else { return String::new() };
        if piece["usage"].is_object() {
            self.usage = piece["usage"].clone();
        }
        let choice = &piece["choices"][0];
        if let Some(why) = choice["finish_reason"].as_str() {
            self.finish = Some(why.to_string());
        }
        for (n, call) in choice["delta"]["tool_calls"].as_array().into_iter().flatten().enumerate() {
            let at = call["index"].as_u64().map_or(n, |i| i as usize).min(127);
            if self.calls.len() <= at {
                self.calls.resize(at + 1, Call::default());
            }
            self.calls[at].take(call);
        }
        let said = words(&choice["delta"]["content"]);
        if said.is_empty() {
            return String::new();
        }
        let mut out = String::new();
        if !self.text_open {
            self.text_open = true;
            out += &event("content_block_start", json!({ "index": 0, "content_block": { "type": "text", "text": "" } }));
        }
        out + &event("content_block_delta", json!({ "index": 0, "delta": { "type": "text_delta", "text": said } }))
    }

    /// Whether the provider said it was finished. A stream that just stops is a broken one.
    pub fn finished(&self) -> bool {
        self.finish.is_some()
    }

    /// The end of the answer: the calls, why it stopped, and what it cost.
    pub fn end(&mut self) -> String {
        if std::mem::replace(&mut self.ended, true) {
            return String::new();
        }
        let mut out = String::new();
        let mut at = 0;
        if self.text_open {
            out += &event("content_block_stop", json!({ "index": 0 }));
            at = 1;
        }
        let calls: Vec<&Call> = self.calls.iter().filter(|c| !c.name.is_empty()).collect();
        for (n, call) in calls.iter().enumerate() {
            out += &event("content_block_start", json!({ "index": at, "content_block": { "type": "tool_use", "id": call.id(n), "name": call.name, "input": {} } }));
            out += &event("content_block_delta", json!({ "index": at, "delta": { "type": "input_json_delta", "partial_json": call.input().to_string() } }));
            out += &event("content_block_stop", json!({ "index": at }));
            at += 1;
        }
        let why = stop_reason(self.finish.as_deref(), !calls.is_empty());
        out += &event("message_delta", json!({ "delta": { "stop_reason": why, "stop_sequence": null }, "usage": usage(&self.usage) }));
        out + &event("message_stop", json!({}))
    }
}

/// An error in Anthropic's shape, as the body of an answer.
pub fn error(status: u16, message: &str) -> Value {
    let kind = match status {
        400 | 422 => "invalid_request_error",
        401 => "authentication_error",
        402 | 403 => "permission_error",
        404 => "not_found_error",
        413 => "request_too_large",
        429 => "rate_limit_error",
        503 | 529 => "overloaded_error",
        _ => "api_error",
    };
    json!({ "type": "error", "error": { "type": kind, "message": message } })
}

pub fn error_event(message: &str) -> String {
    format!("event: error\ndata: {}\n\n", error(500, message))
}

/// A rough count for `count_tokens`, which the providers do not have: Claude Code uses it only to judge how full the conversation is. Four characters a token.
pub fn count(ask: &Value) -> u64 {
    let size = |v: &Value| if v.is_null() { 0 } else { v.to_string().len() as u64 };
    (size(&ask["system"]) + size(&ask["messages"]) + size(&ask["tools"])) / 4 + 1
}

/// The part of a request that the provider's complaint is about, when it is one it can do without: they differ in which they take.
pub fn unwanted(complaint: &str, request: &Value) -> Option<&'static str> {
    let complaint = complaint.to_lowercase();
    ["stream_options", "max_tokens", "tool_choice", "top_p", "temperature"].into_iter().find(|f| {
        let named = complaint.contains(f) || (*f == "max_tokens" && (complaint.contains("max_completion_tokens") || complaint.contains("maximum output") || complaint.contains("max output")));
        named && !request[*f].is_null()
    })
}
