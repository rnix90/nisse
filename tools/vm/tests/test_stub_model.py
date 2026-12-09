# SPDX-License-Identifier: GPL-2.0-or-later
"""N-619: the stand-in model plays its script by the number of tool results, answers side requests with text, and speaks the
streamed format the Messages API uses."""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import stub_model  # noqa: E402

SCRIPT = [{"tool": "install_packages", "input": {"names": ["cowsay"]}},
          {"tool": "set_kde_setting", "input": {"file": "kdeglobals", "group": "KDE", "key": "K", "value": "1"}},
          {"text": "All done."}]
TOOLS = [{"name": "Bash"}, {"name": "mcp__plugin_nisse_system__install_packages"},
         {"name": "mcp__plugin_nisse_system__set_kde_setting"}]


def req(results):
    msgs = [{"role": "user", "content": "go"}]
    for i in range(results):
        msgs.append({"role": "assistant", "content": [{"type": "tool_use", "id": f"t{i}", "name": "x", "input": {}}]})
        msgs.append({"role": "user", "content": [{"type": "tool_result", "tool_use_id": f"t{i}", "content": "ok"}]})
    return {"model": "m", "messages": msgs, "tools": TOOLS}


def test_the_script_is_played_in_order_with_the_full_tool_names():
    assert stub_model.next_step(SCRIPT, req(0)) == {"tool": "mcp__plugin_nisse_system__install_packages",
                                                    "input": {"names": ["cowsay"]}}
    assert stub_model.next_step(SCRIPT, req(1))["tool"] == "mcp__plugin_nisse_system__set_kde_setting"
    assert stub_model.next_step(SCRIPT, req(2)) == {"text": "All done."}
    assert stub_model.next_step(SCRIPT, req(5)) == {"text": "Done."}


def test_a_side_request_without_the_tools_gets_text():
    assert stub_model.next_step(SCRIPT, {"messages": [{"role": "user", "content": "title?"}]}) == {"text": "ok"}


def test_the_streamed_tool_call_carries_its_input_as_json():
    pairs = stub_model.events({"tool": "mcp__x", "input": {"a": 1}}, "m", 3)
    names = [e for e, _ in pairs]
    assert names == ["message_start", "content_block_start", "content_block_delta", "content_block_stop", "message_delta",
                     "message_stop"]
    assert json.loads(pairs[2][1]["delta"]["partial_json"]) == {"a": 1}
    assert pairs[4][1]["delta"]["stop_reason"] == "tool_use"
    body = stub_model.sse(pairs).decode()
    assert body.startswith("event: message_start\ndata: {") and body.endswith("\n\n")


def test_the_plain_answer_ends_a_text_turn():
    m = stub_model.message({"text": "hi"}, "m", 1)
    assert m["stop_reason"] == "end_turn" and m["content"][0] == {"type": "text", "text": "hi"}


def deferred_req(results, searched):
    """Claude Code defers MCP tools: they are only named in the conversation until ToolSearch loads them."""
    msgs = [{"role": "user", "content": [{"type": "text", "text": "<system-reminder>deferred: mcp__plugin_nisse_system__install_packages, "
                                           "mcp__plugin_nisse_system__set_kde_setting</system-reminder>go"}]}]
    if searched:
        msgs.append({"role": "assistant", "content": [{"type": "tool_use", "id": "ts", "name": "ToolSearch", "input": {}}]})
        msgs.append({"role": "user", "content": [{"type": "tool_result", "tool_use_id": "ts", "content": "loaded"}]})
    for i in range(results):
        msgs.append({"role": "assistant", "content": [{"type": "tool_use", "id": f"t{i}", "name": "x", "input": {}}]})
        msgs.append({"role": "user", "content": [{"type": "tool_result", "tool_use_id": f"t{i}", "content": "ok"}]})
    tools = [{"name": "Bash"}, {"name": "ToolSearch"}]
    if searched:
        tools += TOOLS[1:]
    return {"model": "m", "messages": msgs, "tools": tools}


def test_deferred_tools_are_loaded_with_tool_search_first():
    step = stub_model.next_step(SCRIPT, deferred_req(0, False))
    assert step["tool"] == "ToolSearch"
    assert step["input"] == {"query": "select:mcp__plugin_nisse_system__install_packages,mcp__plugin_nisse_system__set_kde_setting"}
    # after the search the script starts at its first step; the search's own result does not count as a step
    assert stub_model.next_step(SCRIPT, deferred_req(0, True))["tool"] == "mcp__plugin_nisse_system__install_packages"
    assert stub_model.next_step(SCRIPT, deferred_req(1, True))["tool"] == "mcp__plugin_nisse_system__set_kde_setting"
    assert stub_model.next_step(SCRIPT, deferred_req(2, True)) == {"text": "All done."}


def test_a_request_with_the_hang_marker_stalls_the_first_times_only():
    # N-805: a model that stops answering, so Claude Code shows no sign of life and the daemon's watchdog must act
    stall = stub_model.Stall(marker="nisse-fault-hang", times=1)
    tools = [{"name": "Bash"}]
    asked = {"messages": [{"role": "user", "content": "nisse-fault-hang: say hello"}], "tools": tools}
    other = {"messages": [{"role": "user", "content": "hello"}], "tools": tools}
    title = {"messages": [{"role": "user", "content": "nisse-fault-hang: say hello"}]}
    assert not stall.now(other)
    assert not stall.now(title), "a title or a summary (no tools) is never held"

    assert stall.now(asked)
    assert not stall.now(asked), "only the first time"
    assert not stub_model.Stall(marker="", times=3).now(asked), "no marker, no stall"
