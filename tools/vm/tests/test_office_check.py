# SPDX-License-Identifier: GPL-2.0-or-later
"""N-927k: what tools/vm/office_check.py calls a working Outlook."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import office_check  # noqa: E402

GOOD = {"installed": True, "install_said": "", "registry_keys": 14000, "menu": "wine/Programs/Outlook (classic).desktop", "menu_exec": "/usr/bin/nisse-win-run --in x -- y",
        "minutes_open": 10.0, "unhandled": "", "windows": ["Inbox - Outlook Data File - Outlook"], "draft_after_restart": True, "engine": "nisse-wine"}


def test_everything_that_has_to_be_so():
    assert office_check.judge(GOOD) == []


@pytest.mark.parametrize("change, words", [
    ({"installed": False, "install_said": "ErrorCode 30175"}, "the installer did not finish: ErrorCode 30175"),
    ({"registry_keys": 7}, "Office's registry holds 7 keys"),
    ({"menu": ""}, "Outlook is not in the menu"),
    ({"menu_exec": 'env "WINEPREFIX=/x" wine y'}, "the menu entry does not start through nisse"),
    ({"minutes_open": 1.5}, "Outlook was gone after 1.5 minutes"),
    ({"unhandled": "wine: Unhandled exception 0x216cc30f"}, "it crashed: wine: Unhandled exception 0x216cc30f"),
    ({"windows": ["Program Error"]}, "no Outlook window"),
    ({"draft_after_restart": False}, "the message was not in Drafts after a restart"),
    ({"engine": "wine"}, "it ran with wine and not with nisse's own Wine"),
])
def test_each_failure_has_its_own_sentence(change, words):
    found = office_check.judge({**GOOD, **change})
    assert len(found) == 1 and words in found[0], found


def test_an_install_that_failed_hides_what_follows_from_it():
    assert len(office_check.judge({"installed": False, "install_said": "no network"})) == 1


def test_the_error_of_office_s_installer_is_read_from_its_log():
    log = '"ErrorCode": 0, ... "ErrorCode": 30175, "ErrorType": "AppVISVAPIError", "ErrorMessage": "AppVISVAPIError (OISVAPI::Configure'
    assert office_check.install_error(log) == "30175 AppVISVAPIError"
    assert office_check.install_error('"ErrorCode": 0, "ErrorType": ""') == ""
    # these are the detours it takes when a Windows download service is not there; it goes on without
    assert office_check.install_error('"ErrorCode": 2147746132, "ErrorType": "0x80040154"') == ""


def test_a_hiccup_of_the_download_is_not_the_end():
    assert not office_check.over("30183 HttpTransportError", ended=False, still=1)
    assert office_check.over("30183 HttpTransportError", ended=False, still=8), "nothing has come for four minutes"
    assert not office_check.over("", ended=False, still=8), "it is quiet for a while when it unpacks"
    assert office_check.over("", ended=True, still=0)


def test_text_is_typed_key_by_key():
    assert office_check.keys("aB 1.") == ["a", "shift-b", "spc", "1", "dot"]
