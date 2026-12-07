# SPDX-License-Identifier: GPL-2.0-or-later
"""N-502d: how the boot check tells the screens apart, and what it takes for a pass."""
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import boot_box_check as bbc  # noqa: E402

W, H = 1280, 800
PAPER = (0xf6, 0xf2, 0xe9)


def screen(color=bbc.INK):
    return Image.new("RGB", (W, H), color)


def menu():
    """The nisse menu as the theme lays it out: the logo at the top, the selected row in Ember, the countdown bar."""
    im = screen()
    d = ImageDraw.Draw(im)
    d.ellipse((590, 40, 690, 140), fill=PAPER)
    d.rounded_rectangle((320, 288, 960, 348), 12, fill=bbc.EMBER)
    d.text((600, 380), "Computer Settings", fill=PAPER)
    d.rectangle((395, 656, 800, 680), fill=bbc.EMBER)
    return im


def boxed():
    """What GRUB left on the screen while nisse loaded: its terminal window, the middle 70%, cleared in black."""
    im = menu()
    ImageDraw.Draw(im).rectangle((192, 120, 1088, 680), fill=(0, 0, 0))
    return im


def editor():
    """GRUB's editor or command line over the whole screen: light Unifont lines on black."""
    im = screen((0, 0, 0))
    d = ImageDraw.Draw(im)
    for line in range(6):
        d.text((8, 16 + 16 * line), "linux ($root)/boot/x86_64/loader/linux rd.live.image quiet rhgb", fill=(0xaa, 0xaa, 0xaa))
    return im


def splash():
    """The boot splash: the logo in the middle of the Ink screen and a slim bar under it."""
    im = screen()
    d = ImageDraw.Draw(im)
    d.ellipse((560, 200, 720, 360), fill=PAPER)
    d.rectangle((560, 560, 720, 570), fill=bbc.EMBER)
    return im


def test_each_screen_is_told_apart():
    assert bbc.kind(menu()) == "menu"
    assert bbc.kind(boxed()) == "box"
    assert bbc.kind(screen((0, 0, 0))) == "dark"
    assert bbc.kind(editor()) == "text"
    assert bbc.kind(splash()) == "splash"
    assert bbc.kind(screen((0x20, 0x21, 0x24))) == "other"     # the desktop's own splash, after the boot splash


def test_a_splash_still_being_drawn_is_the_splash_not_a_box():
    """A photo taken while the first splash frame was being copied in, from the top down (box-keys run, 2026-12-07): the
    finished splash above, full-width black rows below, the last row only partly drawn."""
    im = splash()
    d = ImageDraw.Draw(im)
    d.rectangle((0, 660, W - 1, H - 1), fill=(0, 0, 0))
    d.rectangle((0, 659, 500, 659), fill=(0, 0, 0))
    assert bbc.kind(im) == "splash"


def test_a_menu_still_being_drawn_is_the_menu():
    im = menu()
    ImageDraw.Draw(im).rectangle((0, 700, W - 1, H - 1), fill=(0, 0, 0))
    assert bbc.kind(im) == "menu"


def test_the_editor_drawn_in_grubs_old_window_is_a_box_too():
    im = menu()
    im.paste(editor().crop((0, 0, 896, 560)), (192, 120))
    assert bbc.kind(im) == "box"


def test_a_box_over_the_boot_screen_fails():
    problems = bbc.judge_boot(["menu", "menu", "box", "box", "splash"])
    assert problems and "box" in problems[0]


def test_a_dark_screen_between_the_menu_and_the_splash_passes():
    assert bbc.judge_boot(["dark", "menu", "menu", "dark", "dark", "splash", "dark", "other"]) == []


def test_a_boot_that_never_showed_the_menu_and_then_the_splash_fails():
    assert bbc.judge_boot([])
    assert bbc.judge_boot(["menu", "dark", "dark"])
    assert bbc.judge_boot(["splash", "menu", "dark"])


def test_an_installed_disk_may_reach_the_desktop_with_no_splash():
    """On the installed disk under QEMU no splash showed: the screen went from GRUB to the desktop (seen 2026-12-06). There the
    boot ends at the splash or at anything else that is not GRUB's."""
    ends = ("splash", "other")
    assert bbc.judge_boot(["menu", "dark", "dark", "other"], ends) == []
    assert bbc.judge_boot(["menu", "box", "box", "other"], ends)
    assert bbc.judge_boot(["menu", "dark", "dark"], ends)
    assert bbc.judge_boot(["menu", "dark", "other"])                   # the live ISO must show its splash
    assert bbc.gap(["menu", "dark", "dark", "other"], ends) == (2, 2)


def test_a_long_black_screen_between_the_splash_and_the_desktop_fails():
    """N-502e: as shipped, the screen was black for 21 photos between Plymouth's splash and the desktop's own splash on the
    installed disk; with the handover, 6 (KWin's own start). The limit sits between."""
    before = ["dark", "menu", "dark"] + ["splash"] * 19 + ["dark"] * 21 + ["other"] * 11 + ["dark"] + ["other"] * 5
    after = ["dark", "menu", "dark"] + ["splash"] * 43 + ["dark"] * 6 + ["other"] * 10 + ["dark"] + ["other"] * 5
    problems = bbc.judge_handover(before)
    assert problems and "21" in problems[0]
    assert bbc.judge_handover(after) == []
    assert bbc.HANDOVER_LIMIT < 21 and bbc.HANDOVER_LIMIT >= 6


def test_a_handover_with_no_splash_or_no_desktop_fails():
    assert bbc.judge_handover(["dark", "menu", "dark", "other"])               # the splash never showed
    assert bbc.judge_handover(["dark", "splash", "splash", "dark", "dark"])    # nothing drew after it
    assert bbc.judge_handover([])
    assert bbc.judge_handover(["splash", "dark", "other"]) == []


def test_the_time_between_menu_and_splash_is_counted():
    assert bbc.gap(["menu", "menu", "dark", "other", "dark", "splash", "dark"]) == (3, 2)
    assert bbc.gap(["menu", "box", "splash"]) == (1, 0)
    assert bbc.gap(["menu"]) is None


def keys(**changes):
    seen = {"editor": "text", "menu after the editor": "menu", "command line": "text", "menu after the command line": "menu",
            "submenu": "menu", "boot": ["menu", "dark", "dark", "splash"]}
    seen.update(changes)
    return seen


def test_the_keys_show_a_readable_editor_and_command_line_and_the_menu_again():
    assert bbc.judge_keys(keys()) == []
    for step, wrong in (("editor", "box"), ("command line", "dark"), ("menu after the editor", "text"), ("submenu", "other")):
        problems = bbc.judge_keys(keys(**{step: wrong}))
        assert problems and step in problems[0], step
    assert bbc.judge_keys(keys(boot=["menu", "box", "splash"]))
    assert bbc.judge_keys({"broke": "boot (TimeoutError)"})
