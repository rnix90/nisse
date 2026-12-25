# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for the screenshot regression harness (ledger N-113) that need no VM: screens, checking, accepting."""
import sys
from pathlib import Path

import pytest
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import imgdiff  # noqa: E402
import regress  # noqa: E402

SIZE = (1280, 800)
INK = (27, 35, 48)
EMBER = (224, 98, 63)


def png(path, color=INK, size=SIZE, block=None):
    img = Image.new("RGB", size, color)
    if block:
        img.paste(Image.new("RGB", (block[2] - block[0], block[3] - block[1]), EMBER), block[:2])
    img.save(path)
    return path


def seed(directory, names=None, **kw):
    directory.mkdir(parents=True, exist_ok=True)
    for n in names or regress.names():
        size = (1280, 48) if n == "panel" else SIZE
        png(directory / f"{n}.png", size=size, **kw)


def test_the_five_approved_screens_exist_and_names_are_unique():
    assert regress.names()[:5] == ["desktop", "panel", "launcher", "settings", "terminal"]
    assert len(set(regress.names())) == len(regress.names())


APPS = ["writer", "calc", "okular", "xournalpp", "chromium", "kmail", "kate"]


def test_n519_adds_the_lock_screen_the_document_apps_and_the_installer():
    assert regress.names()[5:] == ["lock"] + APPS + ["installer"]


def test_each_document_app_opens_a_real_document_and_hides_the_taskbar_strip():
    for name in APPS:
        s = regress.screen(name)
        assert s.launch and "/tmp/regress/" in s.launch, name
        assert regress.PANEL_STRIP in s.masks, f"{name}: the tray changes between runs, so the taskbar strip is masked"


def test_the_documents_are_put_on_the_guest_or_made_there_before_the_apps_start():
    put = {path for s in regress.SCREENS for path, _ in s.files}
    for doc in ("/tmp/regress/letter.fodt", "/tmp/regress/budget.fods", "/tmp/regress/notes.html", "/tmp/regress/mail.eml",
                "/tmp/regress/garden.py"):
        assert doc in put
    assert "letter.pdf" in (regress.screen("okular").prep or "")


def test_what_the_live_runs_taught_is_kept():
    assert "esc" in regress.screen("writer").keys and "esc" in regress.screen("calc").keys   # LibreOffice's first-run box
    kmail = regress.screen("kmail")
    assert "accountwizard" in (kmail.after or "") and "meta_l-pgup" in kmail.keys          # the wizard, and a small window
    assert "liveinst" in regress.screen("installer").launch and regress.names()[-1] == "installer"


class FakeVm:
    def __init__(self, folder):
        self.folder, self.calls = folder, []

    def sh(self, cmd, timeout=90):
        self.calls.append(("sh", cmd))
        return ("", 0)

    def bg(self, cmd):
        self.calls.append(("bg", cmd))

    def put(self, path, data):
        self.calls.append(("put", path))

    def monitor(self, line):
        self.calls.append(("monitor", line))

    def true_colors(self):
        self.calls.append(("true_colors", None))

    def shot(self, name):
        self.calls.append(("shot", name))
        p = self.folder / name
        png(p)
        return p


def test_night_light_is_off_before_the_first_picture(tmp_path, monkeypatch):
    # 2026-12-08: a run after midnight shot every screen through Night Light's warm tint (15 to 99 percent changed); the goldens
    # are true colors, so a capture switches it off first, whatever the time of day
    monkeypatch.setattr("time.sleep", lambda s: None)
    vm = FakeVm(tmp_path)
    regress.capture(vm, tmp_path / "out", only=["desktop"])
    kinds = [k for k, _ in vm.calls]
    assert "true_colors" in kinds and kinds.index("true_colors") < kinds.index("shot")


def test_capture_puts_files_runs_prep_launches_then_sends_keys_and_shoots(tmp_path, monkeypatch):
    monkeypatch.setattr("time.sleep", lambda s: None)
    vm = FakeVm(tmp_path)
    regress.capture(vm, tmp_path / "out", only=["writer", "okular", "kmail"])
    kinds = [(k, v) for k, v in vm.calls]
    w = kinds.index(("bg", regress.screen("writer").launch))
    assert ("put", "/tmp/regress/letter.fodt") in kinds[:w]
    assert ("monitor", "sendkey esc") in kinds[w:]
    o = kinds.index(("bg", regress.screen("okular").launch))
    assert ("sh", regress.screen("okular").prep) in kinds[:o]
    k = kinds.index(("bg", regress.screen("kmail").launch))
    assert ("sh", regress.screen("kmail").after) in kinds[k:]
    assert {p.name for p in (tmp_path / "out").iterdir()} == {"writer.png", "okular.png", "kmail.png"}


def test_capture_closes_every_app_between_screens(tmp_path, monkeypatch):
    monkeypatch.setattr("time.sleep", lambda s: None)
    vm = FakeVm(tmp_path)
    regress.capture(vm, tmp_path / "out", only=["writer", "calc"])
    closes = [v for k, v in vm.calls if k == "sh" and v == regress.CLOSE]
    assert len(closes) >= 3
    for prog in ("soffice.bin", "okular", "xournalpp", "chromium", "kmail", "kate", "konsole", "systemsettings"):
        assert prog in regress.CLOSE


def test_close_matches_programs_whose_names_the_kernel_cuts_and_kills_what_outlives_it():
    # a process name is cut to 15 characters ("chromium-browse"), so pkill -x chromium-browser never matched (stability run, 2026-12-07)
    assert "pkill -x chromium-browser" not in regress.CLOSE and "pkill -f chromium-browser" in regress.CLOSE
    assert "pkill -9 -x kmail" in regress.CLOSE          # a KMail window outlived its pkill in the same run


def test_the_lock_screen_is_locked_through_the_screensaver_and_unlocked_after_the_shot(tmp_path, monkeypatch):
    monkeypatch.setattr("time.sleep", lambda s: None)
    vm = FakeVm(tmp_path)
    regress.capture(vm, tmp_path / "out", only=["lock"])
    calls = vm.calls
    lock = next(i for i, c in enumerate(calls) if c[0] == "sh" and "org.freedesktop.ScreenSaver" in c[1] and " Lock" in c[1])
    shot = next(i for i, c in enumerate(calls) if c == ("shot", "raw_lock.png"))
    assert lock < shot
    assert ("monitor", "sendkey ret") in calls[shot:]


def test_the_panel_is_cut_from_the_desktop_shot_not_captured_alone():
    panel = regress.screen("panel")
    assert panel.crop_of == "desktop" and panel.crop is not None
    assert panel.launch is None and panel.action is None


def test_build_screens_cuts_the_panel_strip_off_the_bottom_of_the_desktop():
    desktop = Image.new("RGB", SIZE, INK)
    desktop.paste(Image.new("RGB", (SIZE[0], 50), EMBER), (0, SIZE[1] - 50))
    built = regress.build_screens({"desktop": desktop})
    assert set(built) == {"desktop", "panel"}
    assert built["panel"].size[0] == SIZE[0] and built["panel"].size[1] < 100
    assert built["panel"].getpixel((10, built["panel"].size[1] - 2)) == EMBER


def test_the_terminal_screen_prints_fixed_text_so_no_prompt_or_time_leaks_in():
    cmd = regress.screen("terminal").launch
    assert "konsole" in cmd and "date" not in cmd and "$PS1" not in cmd


def test_matching_screens_pass(tmp_path):
    seed(tmp_path / "actual")
    seed(tmp_path / "golden")
    rows = regress.evaluate(tmp_path / "actual", tmp_path / "golden")
    assert [r.name for r in rows] == regress.names()
    assert all(r.status == "pass" for r in rows)


def test_an_altered_screen_fails_and_writes_a_diff_image(tmp_path):
    seed(tmp_path / "actual")
    seed(tmp_path / "golden")
    png(tmp_path / "actual" / "launcher.png", block=(100, 100, 600, 500))
    rows = {r.name: r for r in regress.evaluate(tmp_path / "actual", tmp_path / "golden")}
    assert rows["launcher"].status == "fail" and rows["launcher"].result.fraction > 0.1
    assert rows["desktop"].status == "pass"
    diff = tmp_path / "actual" / "diff" / "launcher.png"
    assert diff.is_file() and Image.open(diff).size == SIZE


def test_a_change_inside_the_clock_mask_does_not_fail_the_desktop(tmp_path):
    seed(tmp_path / "actual")
    seed(tmp_path / "golden")
    box = imgdiff.box_from_fractions(regress.screen("desktop").masks[0], SIZE)
    png(tmp_path / "actual" / "desktop.png", block=box)
    rows = {r.name: r for r in regress.evaluate(tmp_path / "actual", tmp_path / "golden")}
    assert rows["desktop"].status == "pass"


def test_a_missing_golden_or_a_missing_capture_is_reported_not_passed(tmp_path):
    seed(tmp_path / "actual", names=["desktop", "panel"])
    seed(tmp_path / "golden", names=["desktop", "launcher"])
    rows = {r.name: r.status for r in regress.evaluate(tmp_path / "actual", tmp_path / "golden")}
    assert rows["desktop"] == "pass"
    assert rows["panel"] == "no-golden"
    assert rows["launcher"] == "no-capture"
    assert rows["settings"] == "no-capture" and rows["terminal"] == "no-capture"


def test_only_limits_which_screens_are_checked(tmp_path):
    seed(tmp_path / "actual")
    seed(tmp_path / "golden")
    rows = regress.evaluate(tmp_path / "actual", tmp_path / "golden", only=["panel", "desktop"])
    assert [r.name for r in rows] == ["desktop", "panel"]


def test_tolerance_and_threshold_are_passed_through(tmp_path):
    seed(tmp_path / "actual")
    seed(tmp_path / "golden")
    png(tmp_path / "actual" / "settings.png", block=(0, 0, 100, 100))  # 0.98 percent of the screen
    strict = {r.name: r.status for r in regress.evaluate(tmp_path / "actual", tmp_path / "golden")}
    loose = {r.name: r.status for r in regress.evaluate(tmp_path / "actual", tmp_path / "golden", tolerance=0.02)}
    assert strict["settings"] == "fail" and loose["settings"] == "pass"


def test_accept_copies_the_capture_over_the_golden(tmp_path):
    seed(tmp_path / "actual", color=EMBER)
    seed(tmp_path / "golden")
    regress.accept(tmp_path / "actual", tmp_path / "golden", ["terminal"])
    assert Image.open(tmp_path / "golden" / "terminal.png").getpixel((5, 5)) == EMBER
    assert Image.open(tmp_path / "golden" / "desktop.png").getpixel((5, 5)) == INK


def test_accept_creates_the_golden_folder_and_refuses_unknown_or_missing_screens(tmp_path):
    seed(tmp_path / "actual", names=["desktop"])
    regress.accept(tmp_path / "actual", tmp_path / "new" / "golden", ["desktop"])
    assert (tmp_path / "new" / "golden" / "desktop.png").is_file()
    with pytest.raises(ValueError):
        regress.accept(tmp_path / "actual", tmp_path / "golden", ["nonsense"])
    with pytest.raises(FileNotFoundError):
        regress.accept(tmp_path / "actual", tmp_path / "golden", ["panel"])


def test_check_exits_zero_on_a_match_and_one_on_a_changed_screen(tmp_path, capsys):
    seed(tmp_path / "actual")
    seed(tmp_path / "golden")
    argv = ["check", "--actual", str(tmp_path / "actual"), "--golden", str(tmp_path / "golden")]
    assert regress.main(argv) == 0
    png(tmp_path / "actual" / "settings.png", block=(0, 0, 640, 400))
    assert regress.main(argv) == 1
    out = capsys.readouterr().out
    assert "FAIL settings" in out and "PASS desktop" in out


def test_check_exits_one_when_anything_is_missing(tmp_path):
    seed(tmp_path / "actual", names=["desktop"])
    seed(tmp_path / "golden")
    assert regress.main(["check", "--actual", str(tmp_path / "actual"), "--golden", str(tmp_path / "golden")]) == 1


def test_the_accept_command_takes_screen_names_or_all(tmp_path):
    seed(tmp_path / "actual", color=EMBER)
    base = ["--actual", str(tmp_path / "actual"), "--golden", str(tmp_path / "golden")]
    assert regress.main(["accept", "desktop", *base]) == 0
    assert [p.name for p in (tmp_path / "golden").glob("*.png")] == ["desktop.png"]
    assert regress.main(["accept", "--all", *base]) == 0
    assert len(list((tmp_path / "golden").glob("*.png"))) == len(regress.names())
    assert regress.main(["accept", "bogus", *base]) == 2


def test_the_lock_screens_big_clock_and_date_are_masked(tmp_path):
    # measured on the 2026-12-06 ISO: the time and date are drawn centered in x 445-835, y 70-252 of 1280x800
    box = imgdiff.box_from_fractions(regress.LOCK_CLOCK, SIZE)
    assert box[0] <= 445 - 100 and box[2] >= 835 + 100 and box[1] <= 70 - 10 and box[3] >= 252 + 10
    assert regress.screen("lock").masks == (regress.LOCK_CLOCK,)
    seed(tmp_path / "golden", ["lock"])
    seed(tmp_path / "actual", ["lock"], block=(450, 80, 830, 250))
    assert regress.evaluate(tmp_path / "actual", tmp_path / "golden", ["lock"])[0].status == "pass"


def test_a_program_is_waited_for_until_it_has_drawn():
    # 2026-12-25: with an image being built beside the test, the browser, the mail program and the installer were photographed as an empty desktop
    desktop = Image.new("RGB", SIZE, (20, 20, 30))
    half, whole = desktop.copy(), desktop.copy()
    half.paste((90, 90, 90), (100, 100, 900, 600))
    whole.paste((250, 250, 250), (100, 100, 900, 600))
    looks, slept = [desktop, desktop, half, whole, whole], []
    assert regress.wait_until_drawn(lambda: looks.pop(0), desktop, slept.append)
    assert looks == [] and len(slept) == 4
    assert not regress.wait_until_drawn(lambda: desktop, desktop, slept.append, tries=3), "a program that never opens is not waited for without end"
