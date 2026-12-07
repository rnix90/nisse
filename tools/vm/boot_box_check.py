#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-502d: no black box over the boot screen while nisse loads.

GRUB clears its terminal window in black just before it runs the chosen entry. With GRUB's own window, the middle 70% of the
screen, that left a black box over the nisse menu until the splash (found in the hand test of 2026-12-04); the theme now makes
the window the whole screen. This check boots a live ISO or an installed disk under QEMU, photographs the screen about twice a
second from the menu to the splash, and judges every photo.

    boot_box_check.py live --iso ISO --work DIR [--bios]   the countdown runs out: the menu, then the splash, and never a box
    boot_box_check.py keys --iso ISO --work DIR            E shows the editor over the whole screen, Esc the menu again, C the
                                                           command line, Esc the menu, m the More Ways to Start menu, and s
                                                           starts nisse from it with no box
    boot_box_check.py installed --install-dir DIR --work DIR [--rpms DIR]
                                                           an installed disk (on a throwaway overlay; the RPMs installed first):
                                                           the menu shown once, Enter, then the splash or the desktop (no splash
                                                           showed on the installed disk under QEMU) and never a box
    boot_box_check.py handover --iso ISO | --install-dir DIR --work DIR [--rpms DIR]
                                                           N-502e: from power-on to the login screen or the desktop, the boot
                                                           splash stays until something else draws (at most HANDOVER_LIMIT black
                                                           photos between); on an installed disk the kernel line gets TEST_CMDLINE
    boot_box_check.py judge SHOT [SHOT ...]                judge photos taken elsewhere, in order

A box is a photo with black and Ink side by side; a screen that is dark all over is not one. The photos stay in DIR/shots.
Exit 0 when every check passes, 1 otherwise (the reasons are printed).
"""
import argparse
import random
import subprocess
import socket
import sys
import time
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))

import firstboot_check  # noqa: E402
import live_claude_check  # noqa: E402
import livevm  # noqa: E402
import vmserver  # noqa: E402

INK = (0x1b, 0x23, 0x30)
EMBER = (0xe0, 0x62, 0x3f)
EVERY = 0.5          # seconds between photos
SAID = {"menu": "the menu", "box": "a black box over the boot screen", "dark": "a dark screen", "text": "light text on a dark screen",
        "splash": "the boot splash", "other": "something else (the desktop)", None: "nothing"}
INSTALLED_ENDS = ("splash", "other")
# N-502e: the most photos (two a second) that may be black between the boot splash and the login screen or the desktop. KWin's own
# start stays black (5 to 8 photos on the installed disk under QEMU); as shipped it was 21 there, because Plymouth quit first.
HANDOVER_LIMIT = 10
TEST_CMDLINE = "rhgb quiet plymouth.ignore-serial-consoles"    # what the harness's installed disk lacks for the splash to draw
KEY_STEPS = (("editor", "e", "text"), ("menu after the editor", "esc", "menu"), ("command line", "c", "text"),
             ("menu after the command line", "esc", "menu"), ("submenu", "m", "menu"))


def kind(img):
    """What a photo of the screen shows: menu, box, dark, text, splash or other. Only the shares of the colors count, so any
    screen size will do."""
    a = np.asarray(img.convert("RGB"), dtype=np.int16)
    h, w, _ = a.shape
    drawn = _drawn_rows(a.max(axis=2) < 10)
    if drawn < h:
        # A frame caught while it was copied in from the top down: judge the part already drawn, in the whole screen's places
        # (a QEMU screendump can land mid-copy; GRUB's old box was a window in the middle, never a band to the bottom edge).
        a = a[:drawn]
    black = a.max(axis=2) < 10
    ink = (np.abs(a - np.array(INK)) <= 6).all(axis=2)
    ember = (np.abs(a - np.array(EMBER)) <= 40).all(axis=2)
    light = a.min(axis=2) > 140

    def share(mask, top, bottom, left, right):
        part = mask[int(h * top):int(h * bottom), int(w * left):int(w * right)]
        return part.mean() if part.size else 0.0

    if black.mean() >= 0.08 and ink.mean() >= 0.08:
        return "box"
    if black.mean() >= 0.85:
        return "text" if light.mean() >= 0.0005 else "dark"
    if ink.mean() >= 0.5:
        if share(ember, 0.30, 0.50, 0.25, 0.75) >= 0.02:      # the selected row, an Ember box below the logo
            return "menu"
        if share(light, 0.15, 0.60, 0.35, 0.65) >= 0.01:      # the logo in the middle of the screen
            return "splash"
    return "other"


def _drawn_rows(black):
    """How many rows from the top a frame had drawn when it was photographed: the whole height, unless the screen ends in a band of
    all-black rows (and at most one partly drawn row above it) under a top part that is mostly not black. A screen that is dark all
    over, or black in the middle only, keeps its whole height."""
    h = black.shape[0]
    full = black.mean(axis=1) >= 0.99
    r = h
    while r > 0 and full[r - 1]:
        r -= 1
    if r == h or r < h * 0.3:
        return h
    top = r - 1 if black[r - 1].mean() > 0.01 else r   # the row being drawn when the photo was taken
    return top if black[:top].mean() < 0.05 else h


def _end(kinds, ends):
    """The index of the first photo after the last menu whose kind is in ENDS (the boot has left GRUB), or None."""
    menus = [i for i, k in enumerate(kinds) if k == "menu"]
    if not menus:
        return None
    return next((i for i in range(menus[-1] + 1, len(kinds)) if kinds[i] in ends), None)


def judge_boot(kinds, ends=("splash",)):
    """What is wrong with the photos of one boot, in order; empty when it passed. The boot must leave the menu for a photo of a
    kind in ENDS: the splash on the live ISO; on an installed disk under QEMU no splash showed, so there the desktop counts too."""
    problems = []
    boxes = [i for i, k in enumerate(kinds) if k == "box"]
    if boxes:
        problems.append(f"a black box over the boot screen in {len(boxes)} photo(s), the first is photo {boxes[0]}")
    if "menu" not in kinds:
        problems.append("no photo shows the nisse menu")
    elif _end(kinds, ends) is None:
        problems.append("no photo after the menu shows " + " or ".join(SAID[e] for e in ends))
    return problems


def gap(kinds, ends=("splash",)):
    """(photos between the last menu and the end of the boot, how many of them were dark); None without both."""
    end = _end(kinds, ends)
    if end is None:
        return None
    last_menu = max(i for i, k in enumerate(kinds) if k == "menu")
    between = kinds[last_menu + 1:end]
    return len(between), between.count("dark")


def judge_handover(kinds, limit=None):
    """N-502e: what is wrong with the photos from power-on to the desktop; empty when it passed. After the boot splash at most
    LIMIT photos may be black before the login screen or the desktop's own splash draws (KWin's own start stays black)."""
    limit = HANDOVER_LIMIT if limit is None else limit
    if "splash" not in kinds:
        return ["no photo shows the boot splash"]
    first = kinds.index("splash")
    after = next((i for i in range(first, len(kinds)) if kinds[i] not in ("splash", "dark")), None)
    if after is None:
        return ["nothing drew after the boot splash"]
    last_splash = max(i for i in range(first, after) if kinds[i] == "splash")
    black = after - last_splash - 1
    if black > limit:
        return [f"the screen was black for {black} photos (more than {limit}) between the boot splash and the login screen or desktop"]
    return []


def judge_keys(seen):
    """What is wrong with the run of keys (see KEY_STEPS, then a boot from the submenu); empty when it passed."""
    if seen.get("broke"):
        return [f"the check broke off at {seen['broke']}"]
    problems = [f"{step}: the screen shows {SAID.get(seen.get(step), seen.get(step))}, not {SAID[want]}"
                for step, _key, want in KEY_STEPS if seen.get(step) != want]
    problems += [f"starting nisse from the submenu: {p}" for p in judge_boot(seen.get("boot", []))]
    return problems


def runs(kinds):
    """The photos in short: 'menu x12, dark x8, splash x3'."""
    out = []
    for k in kinds:
        if out and out[-1][0] == k:
            out[-1][1] += 1
        else:
            out.append([k, 1])
    return ", ".join(f"{k} x{n}" for k, n in out)


class Monitor:
    """QEMU's monitor, held open, so that photos and keys need no new connection each time."""

    def __init__(self, port, timeout=60):
        end = time.time() + timeout
        while True:
            try:
                self.sock = socket.create_connection(("127.0.0.1", port), timeout=5)
                break
            except OSError:
                if time.time() > end:
                    raise
                time.sleep(0.3)
        self.sock.settimeout(0.05)

    def send(self, line):
        try:                                    # what the monitor said to the last command
            while self.sock.recv(65536):
                pass
        except OSError:
            pass
        self.sock.sendall((line + "\n").encode())

    def shot(self, path):
        path = Path(path).resolve()
        path.unlink(missing_ok=True)
        self.send(f"screendump {path.as_posix()} -f png")
        end = time.time() + 10
        while time.time() < end:
            if path.exists():
                try:
                    with Image.open(path) as im:
                        im.load()
                        return im.copy()
                except (OSError, SyntaxError, ValueError):     # still being written
                    pass
            time.sleep(0.05)
        raise TimeoutError(f"QEMU wrote no photo {path.name}")

    def key(self, name):
        self.send(f"sendkey {name}")

    def close(self):
        self.sock.close()


class Film:
    """Photos of the screen in order, each judged as it is taken."""

    def __init__(self, monitor, folder):
        self.mon, self.folder = monitor, Path(folder)
        self.folder.mkdir(parents=True, exist_ok=True)
        self.kinds, self.times = [], []

    def take(self, label=""):
        name = f"{len(self.kinds):03d}" + (f"-{label.replace(' ', '-')}" if label else "") + ".png"
        self.times.append(time.time())
        self.kinds.append(kind(self.mon.shot(self.folder / name)))
        return self.kinds[-1]

    def until(self, want, seconds, after=0):
        """Photograph every EVERY seconds until a photo shows WANT, a kind or a tuple of kinds (then AFTER more), or SECONDS
        pass; True when it was seen."""
        wanted = (want,) if isinstance(want, str) else tuple(want)
        end = time.time() + seconds
        while time.time() < end:
            began = time.time()
            if self.take() in wanted:
                for _ in range(after):
                    time.sleep(EVERY)
                    self.take()
                return True
            time.sleep(max(0.0, EVERY - (time.time() - began)))
        return False

    def report(self, first=0, ends=("splash",)):
        kinds = self.kinds[first:]
        print("photos: " + runs(kinds), flush=True)
        found = gap(kinds, ends)
        if found:
            last_menu = max(i for i, k in enumerate(kinds) if k == "menu")
            seconds = self.times[first + _end(kinds, ends)] - self.times[first + last_menu]
            print(f"from the last photo of the menu to the first of {' or '.join(SAID[e] for e in ends)}: {seconds:.1f} s, "
                  f"{found[0]} photo(s) between, {found[1]} of them dark", flush=True)
        (self.folder / "kinds.txt").write_text("".join(f"{i:03d} {k}\n" for i, k in enumerate(self.kinds)), encoding="ascii")


def start_iso(iso, work, bios=False, mem=4096):
    """QEMU on the ISO with no window: UEFI (the host QEMU's edk2) at 1920 x 1080 as in the hand test, or BIOS. Returns
    (process, monitor port)."""
    port = random.randint(30000, 39000)
    if bios:
        firmware, video = [], ["-vga", "std"]
    else:
        nvram = work / "OVMF_VARS.fd"
        nvram.write_bytes((livevm.QEMU_DIR / "share" / "edk2-i386-vars.fd").read_bytes())
        code = (livevm.QEMU_DIR / "share" / "edk2-x86_64-code.fd").as_posix()
        firmware = ["-drive", f"if=pflash,format=raw,unit=0,readonly=on,file={code}",
                    "-drive", f"if=pflash,format=raw,unit=1,file={nvram.as_posix()}"]
        video = ["-device", "virtio-vga,xres=1920,yres=1080"]
    cmd = [str(livevm.QEMU_DIR / "qemu-system-x86_64.exe"), "-machine", "q35", "-accel", "whpx,kernel-irqchip=off", "-cpu", "max",
           "-smp", "2", "-m", str(mem), *firmware, "-cdrom", str(iso), "-boot", "d", *video,
           "-monitor", f"tcp:127.0.0.1:{port},server,nowait", "-display", "none", "-serial", f"file:{(work / 'serial.log').as_posix()}"]
    return subprocess.Popen(cmd, creationflags=0x08000000), port


def stop(proc):
    try:
        proc.kill()
    except Exception:          # noqa: BLE001 - already gone
        pass
    subprocess.run(["taskkill", "/F", "/PID", str(proc.pid)], capture_output=True)


def finish(problems, passed):
    for p in problems:
        print("FAIL: " + p)
    if problems:
        return 1
    print("PASS: " + passed)
    return 0


def live(args, work):
    proc, port = start_iso(args.iso, work, bios=args.bios)
    mon, broke = None, None
    try:
        mon = Monitor(port)
        film = Film(mon, work / "shots")
        if film.until("menu", 120):
            film.until("splash", 150, after=2)      # the countdown runs out by itself
    except Exception as e:     # noqa: BLE001 - a broken run is a failed check, said in words
        broke = f"{type(e).__name__}: {str(e)[:200]}"
    finally:
        if mon:
            mon.close()
        stop(proc)
    if broke:
        return finish([f"the check broke off: {broke}"], "")
    film.report()
    return finish(judge_boot(film.kinds), "the menu, then the splash, and no box over the boot screen")


def keys(args, work):
    proc, port = start_iso(args.iso, work)
    mon, seen = None, {}
    try:
        mon = Monitor(port)
        film = Film(mon, work / "shots")
        if not film.until("menu", 120):
            raise TimeoutError("the menu did not show")
        for step, key, _want in KEY_STEPS:
            mon.key(key)
            time.sleep(2.5)
            seen[step] = film.take(step)
            print(f"{step}: {SAID.get(seen[step])}", flush=True)
        first = len(film.kinds) - 1
        mon.key("s")                                  # Start nisse with a Serial Console, the submenu's hotkey
        film.until("splash", 150, after=2)
        seen["boot"] = film.kinds[first:]
        film.report(first)
    except Exception as e:     # noqa: BLE001
        seen["broke"] = f"{type(e).__name__}: {str(e)[:200]}"
    finally:
        if mon:
            mon.close()
        stop(proc)
    return finish(judge_keys(seen), "E and C fill the screen with readable text, Esc brings the menu back, and the submenu starts "
                                    "nisse with no box")


def installed(args, work):
    install = Path(args.install_dir)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    vm = livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)
    mon, broke, film = None, None, None
    try:
        firstboot_check.login(vm, user, password)
        if args.rpms:
            firstboot_check.install_rpms(vm, args.rpms)
        print("theme package: " + live_claude_check.ask(vm, "q", "rpm -q nisse-grub-theme", 30), flush=True)
        print("the boot partition's theme: " + (live_claude_check.ask(
            vm, "t", "S grep -E '^terminal-' /boot/grub2/themes/nisse/theme.txt || echo 'no terminal lines'", 30) or "(no answer)"), flush=True)
        # why no splash may show here (a finding, not part of the verdict)
        print("kernel line: " + live_claude_check.ask(vm, "k", "cat /proc/cmdline", 30), flush=True)
        print("Plymouth: " + live_claude_check.ask(
            vm, "p", "plymouth-set-default-theme 2>&1; S lsinitrd /boot/initramfs-$(uname -r).img 2>/dev/null | grep -c plymouth", 120), flush=True)
        _, code = vm.run("S grub2-editenv - set menu_show_once=1; sync", 60)
        if code != 0:
            raise RuntimeError("could not ask GRUB to show the menu once")
        vm.close()                 # a guest restart hangs under WHPX (N-307): power-cycle on the same disk and firmware variables
        time.sleep(3)
        vm = livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)
        mon = Monitor(vm.mon_port)
        film = Film(mon, work / "shots")
        if film.until("menu", 150):
            mon.key("ret")         # GRUB clears its window before any chosen entry runs, as when the countdown runs out
            # until the boot leaves GRUB (later screens, such as the first-boot setup, are not judged)
            film.until(INSTALLED_ENDS, 150, after=2)
    except Exception as e:     # noqa: BLE001
        broke = f"{type(e).__name__}: {str(e).split('; tail:')[0][:200]}"
    finally:
        if mon:
            mon.close()
        vm.close()
    if broke:
        return finish([f"the check broke off: {broke}"], "")
    film.report(ends=INSTALLED_ENDS)
    return finish(judge_boot(film.kinds, INSTALLED_ENDS), "the installed disk's menu, then the splash or the desktop, and no box over "
                                                         "the boot screen")


def film_handover(film, seconds=240):
    """Photograph from power-on until something other than the splash or a black screen follows the boot splash (then 4 more)."""
    end = time.time() + seconds
    while time.time() < end:
        began = time.time()
        film.take()
        if "splash" in film.kinds and any(k not in ("splash", "dark") for k in film.kinds[film.kinds.index("splash"):]):
            for _ in range(4):
                time.sleep(EVERY)
                film.take()
            return
        time.sleep(max(0.0, EVERY - (time.time() - began)))


def handover(args, work):
    """N-502e: from power-on to the login screen or the desktop, the boot splash stays until something else draws."""
    mon, broke, film = None, None, None
    if args.iso:
        proc, port = start_iso(args.iso, work)
        try:
            mon = Monitor(port)
            film = Film(mon, work / "shots")
            film_handover(film)
        except Exception as e:     # noqa: BLE001
            broke = f"{type(e).__name__}: {str(e)[:200]}"
        finally:
            if mon:
                mon.close()
            stop(proc)
    else:
        install = Path(args.install_dir)
        user, password = (install / "harness-login.txt").read_text().split()
        overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
        (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
        video = ["-vga", "none", "-device", "virtio-vga,xres=1920,yres=1080"]     # as on the live ISO: the splash at 1920 x 1080

        def start():
            return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False, extra_args=video)

        vm = start()
        try:
            firstboot_check.login(vm, user, password)
            if args.rpms:
                firstboot_check.install_rpms(vm, args.rpms)
            # the harness's install leaves rhgb, quiet and plymouth.ignore-serial-consoles out, so no splash draws: put them on (this
            # overlay only) and write the menu again
            vm.run(f"S grubby --update-kernel=ALL --args='{TEST_CMDLINE}'; S nisse-boot menu >/dev/null 2>&1; sync", 120)
            print("next kernel line: " + live_claude_check.ask(vm, "a", "S grubby --info=DEFAULT | sed -n 's/^args=//p'", 60), flush=True)
            print("splash packages: " + live_claude_check.ask(
                vm, "h", "rpm -q nisse-plymouth nisse-grub-theme; ls /usr/lib/systemd/system/plasmalogin.service.d/ 2>&1", 30), flush=True)
            vm.close()                 # a guest restart hangs under WHPX (N-307): power-cycle
            time.sleep(3)
            vm = start()
            mon = Monitor(vm.mon_port)
            film = Film(mon, work / "shots")
            film_handover(film)
            mon.close()
            mon = None
            firstboot_check.login(vm, user, password)
            print("after the boot (plymouthd running, login manager, splash wait, handover): " + live_claude_check.ask(
                vm, "s", "pgrep -c plymouthd; systemctl is-active plasmalogin plymouth-quit-wait; "
                         "systemctl show -p Result -p ExecMainStatus nisse-splash-handover", 30), flush=True)
            print("the handover said: " + live_claude_check.ask(
                vm, "j", "S journalctl -b -u nisse-splash-handover -o cat --no-pager | tail -3", 60), flush=True)
            print("screen masters: " + live_claude_check.ask(vm, "c", "S sh -c 'cat /sys/kernel/debug/dri/*/clients' | tail -4", 30), flush=True)
        except Exception as e:     # noqa: BLE001
            broke = f"{type(e).__name__}: {str(e).split('; tail:')[0][:200]}"
        finally:
            if mon:
                mon.close()
            vm.close()
    if broke:
        return finish([f"the check broke off: {broke}"], "")
    print("photos: " + runs(film.kinds), flush=True)
    (film.folder / "kinds.txt").write_text("".join(f"{i:03d} {k}\n" for i, k in enumerate(film.kinds)), encoding="ascii")
    return finish(judge_handover(film.kinds), f"the boot splash stayed until the login screen or the desktop drew (at most "
                                              f"{HANDOVER_LIMIT} black photos between)")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("live", "keys"):
        p = sub.add_parser(name)
        p.add_argument("--iso", required=True)
        p.add_argument("--work", required=True, help="a local folder for the photos")
        if name == "live":
            p.add_argument("--bios", action="store_true", help="BIOS (SeaBIOS) instead of UEFI")
    p = sub.add_parser("installed")
    p.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py (target.qcow2, harness-login.txt)")
    p.add_argument("--work", required=True, help="a local folder for the overlay and the photos")
    p.add_argument("--rpms", help="a folder of RPMs to install first (nisse-grub-theme)")
    p.add_argument("--mem", type=int, default=4096)
    p = sub.add_parser("handover")
    where = p.add_mutually_exclusive_group(required=True)
    where.add_argument("--iso")
    where.add_argument("--install-dir", help="the --out folder of install_disk.py (target.qcow2, harness-login.txt)")
    p.add_argument("--work", required=True, help="a local folder for the overlay and the photos")
    p.add_argument("--rpms", help="a folder of RPMs to install first (installed disk only)")
    p.add_argument("--mem", type=int, default=4096)
    p = sub.add_parser("judge")
    p.add_argument("shots", nargs="+")
    args = ap.parse_args(argv)
    if args.cmd == "judge":
        kinds = [kind(Image.open(s)) for s in args.shots]
        print("photos: " + runs(kinds))
        return finish(judge_boot(kinds), "the menu, then the splash, and no box over the boot screen")
    work = Path(args.work)
    if vmserver.is_network_path(work):
        sys.exit(f"boot_box_check: the work folder {work} is on a network drive; use a local one")
    work.mkdir(parents=True, exist_ok=True)
    return {"live": live, "keys": keys, "installed": installed, "handover": handover}[args.cmd](args, work)


if __name__ == "__main__":
    sys.exit(main())
