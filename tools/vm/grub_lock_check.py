#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-518f: the boot menu password on a real GRUB, on a throwaway copy of an installed disk.

    python tools/vm/grub_lock_check.py --install-dir DIR --work W --rpms FOLDER

Locks GRUB editing the way the chip unlock does (`nisse-boot lock-editing`), then:
  1. user.cfg holds the password hash and is root's alone (Fedora's 01_users turns it into the superuser at boot);
  2. a boot with nobody at the keyboard reaches the login (booting asks for no password);
  3. on the boot menu the key E asks for a user name and password, and the screenshots show it (E shows the prompt: e1-prompt.png;
     the right password opens the editor: e2-editor.png; a wrong one does not: e3-wrong.png): the pictures are read by a person
     (the harness has no text to read from GRUB's screen) and the steps are in the printed report;
  4. unlock-editing takes it all off: no user.cfg, and E opens the editor at once (e4-open.png).
Exit 0 when the scripted parts pass; look at the screenshots in W/shots for the rest.
"""
import argparse
import json
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import vmserver  # noqa: E402

PASSWORD = "bootmenu1234"      # letters and digits only: each is one key
WRONG = "bootmenu9999"


def judge(facts):
    problems = []

    def need(ok, text):
        if not ok:
            problems.append(text)

    need(facts.get("locked") == "locked=yes", f"nisse-boot lock-editing did not say locked=yes: {facts.get('locked')!r}")
    need(facts.get("cfg_has_superuser") is True, "user.cfg does not hold the password hash after the lock")
    need(facts.get("user_cfg_mode") == "600", f"user.cfg is not root's alone: {facts.get('user_cfg_mode')!r}")
    need(facts.get("unattended") is True, "a boot with nobody at the keyboard did not reach the login while locked")
    need(facts.get("nisse_rows_open") is True, "a boot row nisse writes lacks --unrestricted in grub.cfg")
    need(facts.get("unlocked") == "locked=no", f"nisse-boot unlock-editing did not say locked=no: {facts.get('unlocked')!r}")
    need(facts.get("cfg_clean") is True, "user.cfg is still there after unlocking (the superuser is still set)")
    need(facts.get("unattended_after") is True, "the boot after unlocking did not reach the login")
    return problems


class Disk:
    def __init__(self, install, work, rpms, mem=4096):
        self.work, self.rpms, self.mem = Path(work), rpms, mem
        self.work.mkdir(parents=True, exist_ok=True)
        (self.work / "shots").mkdir(exist_ok=True)
        install = Path(install)
        self.user, self.password = (install / "harness-login.txt").read_text().split()
        self.overlay = vmserver.make_overlay(install / "target.qcow2", self.work / "overlay.qcow2")
        (self.work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
        self.vm = self.start()

    def start(self):
        return livevm.Vm(None, self.work, mem=self.mem, disks=[self.overlay], fresh_vars=False)

    def login(self):
        firstboot_check.login(self.vm, self.user, self.password)

    def power_cycle(self):
        self.vm.close()
        time.sleep(3)
        self.vm = self.start()

    def shot(self, name):
        return self.vm.shot(f"shots/{name}")

    def keys(self, *names, wait=0.4):
        for n in names:
            self.vm.monitor(f"sendkey {n}")
            time.sleep(wait)

    def hold_menu(self, seconds=18):
        """From power-on, a harmless key every second: the first one GRUB sees stops its countdown, wherever it is by then."""
        for _ in range(seconds):
            self.keys("up", wait=1.0)

    def type(self, text):
        for ch in text:
            self.keys(ch, wait=0.5)

    def run(self, cmd, timeout=120):
        return self.vm.run(cmd, timeout)[0].replace("\r", "")

    def close(self):
        self.vm.close()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms", required=True)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"grub_lock_check: the work folder {args.work} is on a network drive; use a local one")
    facts = {}
    d = Disk(args.install_dir, args.work, args.rpms)
    try:
        d.login()
        firstboot_check.install_rpms(d.vm, args.rpms)
        d.run("S touch /etc/nisse-setup-done; sync", 60)
        # the lock, as the chip unlock's helper makes it: the password on standard input
        # the pipe is inside the root shell: S (the harness's sudo function) feeds the login password on standard input, and
        # the first runs of this check locked the boot menu with that password
        out = d.run("S sh -c 'printf \"" + PASSWORD + "\\n\" | nisse-boot lock-editing'")
        facts["locked"] = next((l for l in out.splitlines() if l.startswith("locked=")), out[-200:])
        # tokens are built so that the console's echo of the command does not contain them
        out = d.run("S sh -c 'grep -q \"^GRUB2_PASSWORD=grub.pbkdf2\" /boot/grub2/user.cfg && echo HAS-HA\"\"SH'")
        facts["cfg_has_superuser"] = "HAS-HASH" in out
        m = re.search(r"MODE=(\d+)", d.run("echo MODE=$(S stat -c %a /boot/grub2/user.cfg)"))
        facts["user_cfg_mode"] = m.group(1) if m else ""
        out = d.run("S awk '/^[[:space:]]*(menuentry|submenu) /{ if ($0 !~ /unrestricted/ && $0 !~ /uefi-firmware/) print \"RESTRI\" \"CTED\" }' "
                    "/boot/grub2/grub.cfg; echo ROWS-CHECK\"\"ED")
        facts["nisse_rows_open"] = "ROWS-CHECKED" in out and "RESTRICTED" not in out
        d.run("S sync", 60)

        # a boot with nobody at the keyboard
        d.power_cycle()
        try:
            d.vm.expect("login:", 300)
            facts["unattended"] = True
        except Exception:  # noqa: BLE001
            facts["unattended"] = False
            d.shot("locked-boot.png")
        # E on the boot menu: the prompt, the right password, a wrong one
        d.power_cycle()
        d.hold_menu()                           # stops the countdown
        d.shot("e0-menu.png")
        d.keys("e")
        time.sleep(1.5)
        d.shot("e1-prompt.png")
        # a wrong password first: refused (GRUB stays authenticated for the rest of the session once the right one is typed)
        d.type("root")
        d.keys("ret")
        time.sleep(1.5)
        d.type(WRONG)
        d.keys("ret")
        time.sleep(1.5)
        d.shot("e3-wrong.png")
        d.keys("ret")                           # "press any key to continue", back to the menu
        time.sleep(1.5)
        d.keys("e")
        time.sleep(1.5)
        d.type("root")
        d.keys("ret")
        time.sleep(1.5)                         # GRUB drops keys typed while it draws the password prompt
        d.type(PASSWORD)
        d.keys("ret")
        time.sleep(1.5)
        d.shot("e2-editor.png")

        # unlock, from a normal boot
        d.power_cycle()
        d.login()
        out = d.run("S nisse-boot unlock-editing")
        facts["unlocked"] = next((l for l in out.splitlines() if l.startswith("locked=")), out[-200:])
        out = d.run("S sh -c '[ ! -e /boot/grub2/user.cfg ] && echo CLEAN-O\"\"K'")
        facts["cfg_clean"] = "CLEAN-OK" in out
        d.run("S sync", 60)
        d.power_cycle()
        d.hold_menu()
        d.keys("e")
        time.sleep(1.5)
        d.shot("e4-open.png")
        d.power_cycle()
        try:
            d.vm.expect("login:", 300)
            facts["unattended_after"] = True
        except Exception:  # noqa: BLE001
            facts["unattended_after"] = False
    finally:
        try:
            d.close()
        except Exception:  # noqa: BLE001
            pass
        for p in Path(args.work).glob("*.qcow2"):
            try:
                p.unlink(missing_ok=True)
            except OSError:
                pass
        (Path(args.work) / "facts.json").write_text(json.dumps(facts, indent=1), encoding="utf-8")
    problems = judge(facts)
    for p in problems:
        print("FAIL: " + p)
    print(f"screenshots: {Path(args.work) / 'shots'} (e1-prompt.png: E asks for a user name; e2-editor.png: the right password opens "
          "the editor; e3-wrong.png: a wrong one does not; e4-open.png: after unlocking E opens the editor at once)")
    if problems:
        return 1
    print("PASS: with the boot menu locked the machine boots with nobody at the keyboard and the grub.cfg has the superuser; unlocking "
          "takes it all off (read the screenshots for the E key)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
