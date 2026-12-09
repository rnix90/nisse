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
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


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


def next_step(script, request):
    """The step to answer this request with: a tool call or a text."""
    first = next((s["tool"] for s in script if "tool" in s), None)
    if first is None or not any(name.endswith(first) for name in offered(request)):
        return {"text": "ok"}
    i = tool_results(request.get("messages", []))
    if i >= len(script):
        return {"text": "Done."}
    step = dict(script[i])
    if "tool" in step:
        # the full name as Claude Code offered it (mcp__plugin_nisse_system__<tool>)
        step["tool"] = next(n for n in offered(request) if n.endswith(step["tool"]))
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
    count = [0]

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
            step = next_step(script, request)
            # whether nisse's machine-wide CLAUDE.md reached the model (N-615): it is part of what Claude Code sends
            nisse_memory = "This computer runs nisse" in json.dumps(request.get("system", "")) + json.dumps(request.get("messages", []))
            log.write(json.dumps({"n": count[0], "tools": sorted(offered(request)), "results": tool_results(request.get("messages", [])),
                                  "answer": step, "nisse_memory": nisse_memory}) + "\n")
            log.flush()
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
