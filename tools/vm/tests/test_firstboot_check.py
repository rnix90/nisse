# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for the first-boot setup check that need no VM (ledger N-306f). The log lines are the ones a real first boot of the
2026-11-28 image wrote."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import firstboot_check  # noqa: E402

GOOD = "[   45.052218] nisse nisse-setup[3055]: loaded 10 choices\n"
BROKEN = (
    '[   45.052176] nisse nisse-setup[3055]: No install choices: "the choices engine timed out"\n'
    "[   45.052218] nisse nisse-setup[3055]: loaded 0 choices\n"
    "[   55.473540] nisse polkitd[922]: Operator of unix-session:1 FAILED to authenticate to gain authorization for action "
    "org.fedoraproject.FirewallD1.config for system-bus-name::1.133 [<unknown>] (owned by unix-user:nisse-setup)\n"
)
PROMPT = "root              3750       2 /usr/lib/polkit-1/polkit-agent-helper-1 tester\n"


def test_a_setup_that_loaded_every_installed_choice_and_asked_for_nothing_passes():
    assert firstboot_check.judge(GOOD, "", expected=10) == []


def test_the_broken_first_boot_is_refused_for_each_thing_that_was_wrong_with_it():
    problems = " / ".join(firstboot_check.judge(BROKEN, "", expected=10))
    assert "timed out" in problems
    assert "0 of 10" in problems
    assert "authorization" in problems


def test_some_choices_missing_is_a_failure_even_when_others_loaded():
    assert firstboot_check.judge(GOOD.replace("10 choices", "9 choices"), "", expected=10) != []


def test_a_password_box_open_during_the_setup_is_a_failure_before_anyone_has_dismissed_it():
    problems = firstboot_check.judge(GOOD, PROMPT, expected=10)
    assert len(problems) == 1 and "password" in problems[0]


def test_a_setup_that_never_listed_its_choices_is_a_failure_not_a_pass():
    assert firstboot_check.judge("", "", expected=10) != []


def test_no_installed_choices_to_expect_means_the_check_itself_is_wrong():
    assert firstboot_check.judge(GOOD.replace("10 choices", "0 choices"), "", expected=0) != []


def test_a_failed_password_of_somebody_else_is_not_blamed_on_the_setup():
    other = BROKEN.splitlines()[2].replace("unix-user:nisse-setup", "unix-user:tester")
    assert firstboot_check.judge(GOOD + other + "\n", "", expected=10) == []


def test_the_count_is_read_out_of_a_serial_console_that_echoes_the_command_back():
    echoed = "grep -l x /usr/share/nisse/choices.d/*.toml | wc -l\r\n10\r\n[tester@nisse ~]$ echo __D1__$?__\n"
    assert firstboot_check.read_count(echoed) == 10
