# SPDX-License-Identifier: GPL-2.0-or-later
"""N-927k: what tools/vm/office_check.py calls a working Outlook."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import office_check  # noqa: E402

GOOD = {"installed": True, "install_said": "", "registry_keys": 14000, "menu": "wine/Programs/Outlook (classic).desktop", "menu_exec": "/usr/bin/nisse-win-run --in x -- y",
        "minutes_open": 10.0, "unhandled": "", "windows": ["Inbox - Outlook Data File - Outlook"], "folder_opened": True, "closed": True, "asked_safe_mode": False, "opened_again": True, "engine": "nisse-wine"}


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
    ({"folder_opened": False}, "a click on a folder did not open it"),
    ({"closed": False}, "Outlook did not end when its window was closed"),
    ({"asked_safe_mode": True}, "it asked for safe mode at the second start"),
    ({"opened_again": False}, "it did not open a second time"),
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
    # its last part is quiet for five minutes and more, and a hiccup it got over long ago is still in its log
    assert not office_check.over("30183 HttpTransportError", ended=False, still=12, there=True)
    assert office_check.over("30183 HttpTransportError", ended=False, still=30, there=True), "a quarter of an hour is too long"


TREE = """
  Root window id: 0x3c7 (the root window) "KWin"
     0x1e00009 "Accept the license agreement": ("outlook.exe" "outlook.exe")  1004x607+138+214  +138+214
     0x1e00004 "Outlook Today - Outlook (Non-Commercial Use) (Unlicensed Product)": ("outlook.exe" "outlook.exe")  1280x1034+0+0  +0+0
        0x1e00005 (has no name): ()  1x1+0+0  +0+0
"""


def test_the_windows_are_read_with_their_places():
    found = office_check.places(TREE)
    assert ("Accept the license agreement", 138, 214, 1004, 607) in found and len(found) == 2


def test_microsofts_first_pages_are_clicked_through_and_no_optional_data_is_sent():
    assert office_check.first_page(office_check.places(TREE)) == ("Accept the license agreement", 640, 636)
    # the left button of this page sends optional data, the right one does not
    assert office_check.first_page([("Getting better together", 140, 147, 1000, 740)]) == ("Getting better together", 938, 822)
    assert office_check.first_page([("Outlook Today - Outlook", 0, 0, 1280, 1034)]) is None
    assert office_check.first_page([]) is None


def test_the_question_about_safe_mode_is_a_dialog_and_not_any_window_of_that_name():
    assert office_check.asks([("Microsoft Outlook", 448, 440, 382, 151)])
    assert not office_check.asks([("Microsoft Outlook", 0, 0, 1, 1), ("Outlook Today - Outlook", 0, 0, 1280, 1034)])
    assert not office_check.asks([("Microsoft Outlook", 0, 0, 1280, 1034)])
