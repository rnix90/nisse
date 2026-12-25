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


# N-306g: nothing meant for a person runs beside the setup. Unit and process lines as a real first boot wrote them.
WIZARD_OWN = (
    "[   29.390475] nisse systemd[2282]: Started app-nisse\\x2dsetup@autostart.service - nisse Setup.\n"
    "[   31.401676] nisse systemd[2282]: Started dbus-:1.1-org.freedesktop.Notifications@0.service.\n"
    "[   25.145676] nisse systemd[2282]: Starting plasma-plasmashell.service - KDE Plasma Workspace...\n"
)
WIZARD_PROCESSES = (
    "nisse-setup      3048 /usr/libexec/nisse-setup\n"
    "nisse-setup      2282 /usr/lib/systemd/systemd --user\n"
    "nisse-setup      3200 /usr/bin/nisse-choices list --json --stage firstboot --no-current\n"
)


def test_the_wizard_itself_and_the_desktop_around_it_are_not_strays():
    assert firstboot_check.judge(GOOD, "", expected=10, started=WIZARD_OWN, running=WIZARD_PROCESSES) == []


def test_a_nisse_service_that_ran_and_exited_is_still_found_in_the_journal():
    ran = "[   29.119833] nisse systemd[2282]: Starting app-nisse\\x2dsunshine\\x2dconfig@autostart.service - Apply Sunshine Settings...\n"
    problems = firstboot_check.judge(GOOD, "", expected=10, started=WIZARD_OWN + ran)
    assert len(problems) == 1 and "sunshine" in problems[0]


def test_sunshine_in_front_of_the_setup_is_refused():
    # its permission box covered the first page on 2026-12-23 and again on 2026-12-25, and this check had not looked for it
    started = "[   36.100000] nisse systemd[2282]: Started app-dev.lizardbyte.app.Sunshine.service - Self-hosted game stream host for Moonlight.\n"
    problems = firstboot_check.judge(GOOD, "", expected=10, started=WIZARD_OWN + started, running=WIZARD_PROCESSES + "nisse-setup      3400 /usr/bin/sunshine\n")
    assert len(problems) == 2 and all("unshine" in p for p in problems)


def test_the_download_kde_connect_and_the_update_notifier_are_refused():
    started = (
        "[   18.987985] nisse systemd[2282]: Starting nisse-fetch-claude.service - Fetch Claude Code from Anthropic...\n"
        "[   29.391547] nisse systemd[2282]: Started app-org.kde.kdeconnect.daemon@autostart.service - KDE Connect.\n"
        "[   29.544323] nisse systemd[2282]: Started app-org.kde.discover.notifier@autostart.service - Discover.\n"
    )
    assert len(firstboot_check.judge(GOOD, "", expected=10, started=started)) == 3


def test_a_program_started_over_the_bus_without_a_unit_of_its_own_is_found_running():
    running = WIZARD_PROCESSES + (
        "nisse-setup      3071 /usr/bin/kdeconnectd\n"
        "nisse-setup      3124 /usr/bin/nisse-panel --background\n"
        "nisse-setup      3130 /usr/bin/bash /usr/bin/nisse-fetch-claude\n"
        "nisse-setup      3137 /usr/libexec/DiscoverNotifier --check-delay 20\n"
    )
    assert len(firstboot_check.judge(GOOD, "", expected=10, running=running)) == 4
