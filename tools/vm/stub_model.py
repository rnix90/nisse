#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-619: a stand-in for the Anthropic Messages API that plays a fixed script, so a real `claude -p` runs a deterministic chain of
tool calls with the real hooks (audit, guard, turn snapshots) in the loop.

    python3 stub_model.py SCRIPT.json PORT       (in the guest; Claude Code is pointed at it with ANTHROPIC_BASE_URL)

SCRIPT is a list of steps: {"tool": NAME, "input": {...}} calls a tool, {"text": "..."} ends the turn with that text. A request
whose tool list has the script's first tool is the scripted conversation: the next step is the number of tool results already
in it. Any other request (a title, a summary) gets a short text. Both the streaming and the plain answer are spoken. The
requests are appended to SCRIPT.requests.jsonl for the check to read.
"""
import json
import os
import re
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


class Stall:
    """N-805: a model that stops answering. A request whose messages hold `marker` is held for STUB_HANG_SECONDS (900) the
    first `times` times, so Claude Code shows no sign of life and the daemon's hung watchdog must act; later ones are
    answered. Set with STUB_HANG_MARKER and STUB_HANG_TIMES (default 1); no marker, no stall."""

    def __init__(self, marker, times=1):
        self.marker, self.left = marker, times

    def now(self, request):
        # only the conversation itself (it offers tools); a title or a summary is answered at once
        if not self.marker or self.left <= 0 or not request.get("tools"):
            return False
        if self.marker not in json.dumps(request.get("messages", [])):
            return False
        self.left -= 1
        return True


def tool_results(messages):
    """How many tool results the conversation already holds."""
    n = 0
    for m in messages:
        content = m.get("content")
        if isinstance(content, list):
            n += sum(1 for c in content if isinstance(c, dict) and c.get("type") == "tool_result")
    return n


def offered(request):
    return {t.get("name") for t in request.get("tools", []) if isinstance(t, dict)}


def full_name(short, text):
    """The full MCP name of a script tool (mcp__plugin_nisse_system__<tool>) as it is named somewhere in the request."""
    m = re.search(r"mcp__\w+?__" + re.escape(short) + r"\b", text)
    return m.group(0) if m else None


def searches(messages):
    """How many ToolSearch calls the conversation holds (their results are not script steps)."""
    n = 0
    for m in messages:
        content = m.get("content")
        if m.get("role") == "assistant" and isinstance(content, list):
            n += sum(1 for c in content if isinstance(c, dict) and c.get("type") == "tool_use" and c.get("name") == "ToolSearch")
    return n


def next_step(script, request):
    """The step to answer this request with: a tool call or a text. Claude Code defers MCP tools (only their names are in the
    conversation until ToolSearch loads them), so a scripted conversation whose tools are not offered yet loads them first."""
    shorts = [s["tool"] for s in script if "tool" in s]
    if not shorts:
        return {"text": "ok"}
    messages = request.get("messages", [])
    text = json.dumps(messages) + json.dumps(request.get("system", ""))
    names = offered(request)
    loaded = {short: next((n for n in names if n.endswith("__" + short)), None) for short in shorts}
    if all(v is None for v in loaded.values()):
        wanted = [full_name(short, text) for short in shorts]
        if not any(wanted) or "ToolSearch" not in names:
            return {"text": "ok"}           # not the scripted conversation (a title, a summary)
        unique = list(dict.fromkeys(w for w in wanted if w))
        return {"tool": "ToolSearch", "input": {"query": "select:" + ",".join(unique)}}
    i = tool_results(messages) - searches(messages)
    if i >= len(script):
        return {"text": "Done."}
    step = dict(script[i])
    if "tool" in step:
        step["tool"] = loaded.get(step["tool"]) or full_name(step["tool"], text) or step["tool"]
    return step


def message(step, model, n):
    """The plain (not streamed) answer."""
    if "tool" in step:
        content = [{"type": "tool_use", "id": f"toolu_stub_{n}", "name": step["tool"], "input": step.get("input", {})}]
        stop = "tool_use"
    else:
        content = [{"type": "text", "text": step["text"]}]
        stop = "end_turn"
    return {"id": f"msg_stub_{n}", "type": "message", "role": "assistant", "model": model, "content": content,
            "stop_reason": stop, "stop_sequence": None, "usage": {"input_tokens": 10, "output_tokens": 10}}


def events(step, model, n):
    """The streamed answer, as (event, data) pairs."""
    m = message(step, model, n)
    start = dict(m, content=[], stop_reason=None)
    out = [("message_start", {"type": "message_start", "message": start})]
    block = m["content"][0]
    if block["type"] == "tool_use":
        out.append(("content_block_start", {"type": "content_block_start", "index": 0,
                                            "content_block": dict(block, input={})}))
        out.append(("content_block_delta", {"type": "content_block_delta", "index": 0,
                                            "delta": {"type": "input_json_delta", "partial_json": json.dumps(block["input"])}}))
    else:
        out.append(("content_block_start", {"type": "content_block_start", "index": 0,
                                            "content_block": {"type": "text", "text": ""}}))
        out.append(("content_block_delta", {"type": "content_block_delta", "index": 0,
                                            "delta": {"type": "text_delta", "text": block["text"]}}))
    out.append(("content_block_stop", {"type": "content_block_stop", "index": 0}))
    out.append(("message_delta", {"type": "message_delta", "delta": {"stop_reason": m["stop_reason"], "stop_sequence": None},
                                  "usage": {"output_tokens": 10}}))
    out.append(("message_stop", {"type": "message_stop"}))
    return out


def sse(pairs):
    return "".join(f"event: {e}\ndata: {json.dumps(d)}\n\n" for e, d in pairs).encode()


def serve(script_path, port):
    script = json.load(open(script_path))
    log = open(script_path + ".requests.jsonl", "a")
    # every request whole, so a check can search all the model was ever sent (N-706: no secret in it)
    bodies = open(script_path + ".bodies.jsonl", "a")
    count = [0]
    stall = Stall(os.environ.get("STUB_HANG_MARKER", ""), int(os.environ.get("STUB_HANG_TIMES", "1")))

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_HEAD(self):
            self.send_response(200)
            self.end_headers()

        def do_GET(self):
            body = json.dumps({"data": [{"id": "claude-stub", "type": "model"}]}).encode()
            self.send_response(200)
            self.send_header("content-type", "application/json")
            self.send_header("content-length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_POST(self):
            length = int(self.headers.get("content-length", "0"))
            request = json.loads(self.rfile.read(length) or b"{}")
            if self.path.split("?")[0].endswith("/count_tokens"):
                body = json.dumps({"input_tokens": 100}).encode()
                self.send_response(200)
                self.send_header("content-type", "application/json")
                self.send_header("content-length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            count[0] += 1
            if stall.now(request):
                time.sleep(float(os.environ.get("STUB_HANG_SECONDS", "900")))
            step = next_step(script, request)
            # whether nisse's machine-wide CLAUDE.md reached the model (N-615): it is part of what Claude Code sends
            nisse_memory = "This computer runs nisse" in json.dumps(request.get("system", "")) + json.dumps(request.get("messages", []))
            log.write(json.dumps({"n": count[0], "tools": sorted(offered(request)), "results": tool_results(request.get("messages", [])),
                                  "answer": step, "nisse_memory": nisse_memory,
                                  "nisse_tools_named": json.dumps(request).count("mcp__plugin_nisse_system__")}) + "\n")
            log.flush()
            bodies.write(json.dumps(request) + "\n")
            bodies.flush()
            model = request.get("model", "claude-stub")
            if request.get("stream"):
                body = sse(events(step, model, count[0]))
                self.send_response(200)
                self.send_header("content-type", "text/event-stream")
                self.send_header("content-length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            else:
                body = json.dumps(message(step, model, count[0])).encode()
                self.send_response(200)
                self.send_header("content-type", "application/json")
                self.send_header("content-length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()


if __name__ == "__main__":
    serve(sys.argv[1], int(sys.argv[2]))
