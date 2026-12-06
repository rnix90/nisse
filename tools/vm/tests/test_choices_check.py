# SPDX-License-Identifier: GPL-2.0-or-later
"""N-306h: what the machine check of the Choices section takes for a pass."""
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import choices_check  # noqa: E402


MESSAGE = "  message:           Changing a nisse choice needs an administrator's password.<br>$(command_line)\n"


def good():
    return {
        "action": "org.nisse.choices.change:\n" + MESSAGE + "  implicit any:      no\n  implicit inactive: no\n  implicit active:   auth_admin\n",
        "formatted": "refused",
        "before": "false",
        "box": True,
        "after": "true",
        "authorized": "org.nisse.choices.change",
        "person": "true",
        "wheel": "nothing",
        "second_box": True,
        "closed": True,
        "limited_closed": True,
        "after_escape": "true",
        "mode": "limited",
        "limited_box": True,
        "after_limited": "true",
    }


def test_a_change_made_with_the_password_and_kept_after_escape_passes():
    assert choices_check.judge(good()) == []


def test_each_thing_that_can_go_wrong_is_said():
    wrong = {
        "action": MESSAGE,
        "formatted": "a box was shown",
        "before": "true",
        "box": False,
        "after": "false",
        # pkexec's own fallback also asks for a password: only what it asked polkit says which action was used
        "authorized": "org.freedesktop.policykit.exec",
        # what the panel is told: it asks as the person
        "person": "false",
        "wheel": "a change was asked for",
        "second_box": False,
        # a box that is still up has changed nothing yet, which must not count as leaving it
        "closed": False,
        "limited_closed": False,
        "after_escape": "false",
        "mode": "full",
        "limited_box": False,
        "after_limited": "false",
    }
    for key, value in wrong.items():
        problems = choices_check.judge({**good(), key: value})
        assert len(problems) == 1, (key, problems)


def test_a_message_polkit_read_only_the_last_line_of_fails():
    # what polkit made of a message written over two lines
    action = good()["action"].replace(MESSAGE, "  message:           $(command_line)\n")
    problems = choices_check.judge({**good(), "action": action})
    assert len(problems) == 1, problems


def test_an_action_that_lets_an_active_person_keep_the_right_fails():
    problems = choices_check.judge({**good(), "action": good()["action"].replace("auth_admin\n", "auth_admin_keep\n")})
    assert len(problems) == 1, problems


def test_a_check_that_broke_off_fails():
    assert choices_check.judge({"broke": "login (TimeoutError)"})
    assert choices_check.judge({})


def picture(text_at=None):
    """A dark sidebar, with a label's stand-in at height text_at."""
    image = Image.new("RGB", (1280, 800), (27, 34, 48))
    if text_at is not None:
        draw = ImageDraw.Draw(image)
        for i in range(0, 90, 7):
            draw.rectangle((choices_check.LABEL_X + i, text_at + 3 + i % 5, choices_check.LABEL_X + i + 3, text_at + 12), fill=(235, 235, 235))
    return image


def test_a_label_is_found_wherever_the_page_stopped():
    label = picture(text_at=300).crop((choices_check.LABEL_X, 300, choices_check.LABEL_X + 98, 317))
    for at in (130, 561, 640):
        assert choices_check.locate(picture(text_at=at), label) == at + 8
    assert choices_check.locate(picture(), label) is None


# at night the desktop's Night Light warms every color on the screen (a run broke off on it)
def test_a_label_is_found_under_night_light():
    label = picture(text_at=300).crop((choices_check.LABEL_X, 300, choices_check.LABEL_X + 98, 317))
    red, green, blue = picture(text_at=410).split()
    warm = Image.merge("RGB", (red, green.point(lambda v: v * 82 // 100), blue.point(lambda v: v * 60 // 100)))
    assert choices_check.locate(warm, label) == 418
    assert choices_check.locate(Image.new("RGB", (1280, 800), (27, 28, 29)), label) is None
