# SPDX-License-Identifier: GPL-2.0-or-later
"""N-515d: what the live-session check of the Claude Code install takes for a pass."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import live_claude_check  # noqa: E402

SENTENCE = "Claude Code needs about 900 MB of free space, and only 310 MB is free."


def fits():
    return {"rpms": "nisse-firstboot-0.1-4.fc44.noarch", "rc": 0, "status": "installed", "version": "2.1.337 (Claude Code)",
            "left": 0, "last": "Installation complete!"}


def small():
    return {"rpms": "nisse-firstboot-0.1-4.fc44.noarch", "rc": 73, "status": "no-room", "version": "", "left": 0,
            "last": SENTENCE, "downloaded_kb": 0}


def test_an_install_that_finished_by_itself_passes():
    assert live_claude_check.judge(fits(), "fits") == []


def test_each_way_the_install_can_go_wrong_is_said():
    for key, value in (("rc", 1), ("status", "failed"), ("version", ""), ("left", 1),
                       ("rpms", "package nisse-firstboot is not installed")):
        assert live_claude_check.judge({**fits(), key: value}, "fits"), key


def test_too_little_room_passes_only_with_the_sentence_and_nothing_downloaded():
    assert live_claude_check.judge(small(), "small") == []
    for key, value in (("rc", 1), ("status", "failed"), ("last", "download failed"), ("downloaded_kb", 400000),
                       ("version", "2.1.337 (Claude Code)"), ("left", 1)):
        assert live_claude_check.judge({**small(), key: value}, "small"), key


def test_an_answer_is_read_from_its_marker_and_not_from_the_echoed_command():
    # the serial console echoes the command first; its marker holds the unexpanded $( ... )
    console = ('echo "@@rc:$( (cat /tmp/fetch.rc) 2>&1 | tr \'\\n\' \' \')@@"\r\n'
               "pcscd.service: Deactivated successfully.\r\n@@rc:0 @@\r\n")
    assert live_claude_check.answer(console, "rc") == "0"
    assert live_claude_check.answer('echo "@@rc:$(cat x)@@"\r\n@@rc:@@\r\n', "rc") == ""
    assert live_claude_check.answer('echo "@@rc:$(cat x)@@"\r\n', "rc") is None


def test_a_check_that_broke_off_fails():
    assert live_claude_check.judge({"broke": "boot (TimeoutError)"}, "fits")
    assert live_claude_check.judge({}, "small")
