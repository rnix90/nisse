#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A stand-in model server for the real Codex CLI (N-921c): speaks just enough of the Responses API (server-sent events) that `codex exec --json`
runs a whole turn with no account and no network. It answers every request from a script (a list of turns), and writes each request body to a log
so a test can see what Codex sent. Not a model: it says what it is told to say.

  codex_stub.py PORT SCRIPT.json LOG.jsonl

SCRIPT.json is a list; the Nth request gets the Nth entry (the last one repeats): {"text": "..."} answers with text, {"call": {"name": ..., "arguments": {...}}}
asks Codex to run a tool, {"status": 401, "body": {...}} answers with an HTTP error. """
import json
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


def sse(events):
    out = b""
    for e in events:
        out += b"event: " + e["type"].encode() + b"\ndata: " + json.dumps(e).encode() + b"\n\n"
    return out


def reply(entry, n):
    rid = f"resp_{n}"
    events = [{"type": "response.created", "response": {"id": rid}}]
    if "call" in entry:
        c = entry["call"]
        events.append({"type": "response.output_item.done", "item": {
            "type": "function_call", "call_id": f"call_{n}", "name": c["name"], "arguments": json.dumps(c["arguments"])}})
    else:
        events.append({"type": "response.output_item.done", "item": {
            "type": "message", "role": "assistant", "id": f"msg_{n}",
            "content": [{"type": "output_text", "text": entry.get("text", "ok")}]}})
    events.append({"type": "response.completed", "response": {"id": rid, "usage": {
        "input_tokens": 10, "input_tokens_details": None, "output_tokens": 5, "output_tokens_details": None, "total_tokens": 15}}})
    return sse(events)


def main():
    port, script_path, log_path = int(sys.argv[1]), sys.argv[2], sys.argv[3]
    script = json.load(open(script_path))
    lock = threading.Lock()
    state = {"n": 0}

    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def do_POST(self):
            body = self.rfile.read(int(self.headers.get("content-length", 0)))
            with lock:
                n = state["n"]
                state["n"] += 1
                with open(log_path, "a") as f:
                    f.write(json.dumps({"path": self.path, "body": json.loads(body or b"{}")}) + "\n")
            entry = script[min(n, len(script) - 1)]
            if "status" in entry:
                data = json.dumps(entry.get("body", {})).encode()
                self.send_response(entry["status"])
                self.send_header("content-type", "application/json")
                self.send_header("content-length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
                return
            data = reply(entry, n)
            self.send_response(200)
            self.send_header("content-type", "text/event-stream")
            self.send_header("content-length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            self.send_response(200)
            self.send_header("content-type", "application/json")
            self.end_headers()
            self.wfile.write(b"{}")

    ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()


if __name__ == "__main__":
    main()
