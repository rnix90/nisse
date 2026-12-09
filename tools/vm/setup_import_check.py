#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-517b's done-when: another nisse imported at a fresh install's setup, through setup's own page.

    python tools/vm/setup_import_check.py --wizard-dir DIR --file EXPORT --work W --rpms FOLDER [--explore]
    python tools/vm/setup_import_check.py --wizard-dir DIR --donor-dir DIR2 --work W --rpms FOLDER

EXPORT is a file transfer_check.py made (machine-a.nisse in its work folder); without it, machine A (a copy of DIR2, an
installed disk with setup done) is filled and exports itself as there. Machine B is a copy of DIR, an install_disk.py
--wizard disk: it gets the RPMs and boots into setup, and nisse-screen walks the wizard to Import From Another nisse, types
the file's path and the passphrase and presses Import, so the page's own KAuth helper runs stage; then it walks the rest.
The person's first graphical login brings the rest in. Judged: the file kept with its passphrase sealed and the choice
filled in by the page, setup finished, and after the first login the app, the SSH key, the Chromium login and the
passwords, with the kept files gone. --explore stops at the import page with a screenshot (for the click positions).
Exit 0 when all pass.
"""
import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import screen_check  # noqa: E402
import transfer_check  # noqa: E402
import vmserver  # noqa: E402

# The import page at 1280x800 (seen in import-page.png of an --explore run, 2026-12-09).
PATH_FIELD = (595, 366)
PASS_FIELD = (640, 417)
IMPORT_BUTTON = (640, 468)
KEPT = transfer_check.KEPT


def judge(facts):
    problems = []

    def need(ok, text):
        if not ok:
            problems.append(text)

    need(facts.get("kept") is True, "setup's import page did not keep the file and its sealed passphrase, root's alone")
    need("true" in str(facts.get("choice_after", "")), "setup's import page did not fill in the choice from the old computer")
    need(facts.get("setup_done") is True, "setup did not finish after the import")
    need(facts.get("app") is True, f"the app ({transfer_check.APP}) was not brought over at the first login")
    need(facts.get("ssh_key") is True and facts.get("ssh_private") is True, "the SSH key was not brought over, private to the person")
    need(facts.get("chromium_login") is True, "the Chromium login was not brought over")
    need(facts.get("wallet_password") is True and facts.get("chromium_key") is True,
         "the first login did not put the passwords in the wallet")
    need(facts.get("kept_gone") is True, "the kept file or its sealed passphrase was still there after the first login")
    return problems


def type_text(guest, text):
    guest.vm.put("/tmp/typed", text.encode())
    guest.run("nisse-screen act type --text-stdin </tmp/typed >/dev/null; rm -f /tmp/typed")


def through_setup(guest, facts, explore, say):
    vm = guest.vm
    guest.screen("observe")
    steps = screen_check.SETUP_STEPS
    at = next(i for i, (name, _) in enumerate(steps) if name == "import")
    for number, (name, command) in enumerate(steps[:at]):
        vm.shot(f"{number:02d}-{name}.png")
        answer = guest.screen(command)
        say(f"setup: {name}")
        if answer is None or not answer.get("ok"):
            facts["stuck_at"] = name
            return False
    time.sleep(3)
    vm.shot("import-page.png")
    if explore:
        return False
    # the page itself: the path, the passphrase, Import
    guest.screen(f"act click {PATH_FIELD[0]} {PATH_FIELD[1]}")
    type_text(guest, "/var/tmp/m.nisse")
    guest.screen(f"act click {PASS_FIELD[0]} {PASS_FIELD[1]}")
    type_text(guest, transfer_check.PASSPHRASE)
    guest.screen(f"act click {IMPORT_BUTTON[0]} {IMPORT_BUTTON[1]}")
    time.sleep(30)
    vm.shot("import-done.png")
    facts["kept"] = guest.marked(f"stat -c '%a %U' {KEPT}/machine.nisse {KEPT}/passphrase.cred | sort -u") == "600 root"
    facts["choice_after"] = guest.marked("""nisse-choices export 2>&1 | grep -x 'screen-remote = [a-z]*'""")
    for number, (name, command) in enumerate(steps[at:], start=at):
        vm.shot(f"{number:02d}-{name}.png")
        answer = guest.screen(command)
        say(f"setup: {name}")
        if answer is None or not answer.get("ok") or answer.get("result", {}).get("no_effect"):
            facts["stuck_at"] = name
            return False
    time.sleep(40)
    facts["setup_done"] = guest.marked("[ -e /etc/nisse-setup-done ] && echo yes").endswith("yes")
    return facts["setup_done"]


def first_login(guest, facts, say):
    guest.screen("observe")
    guest.screen("act click 640 400")        # the clock gives way to the password box
    time.sleep(3)
    guest.screen("observe")
    guest.type_password()
    time.sleep(40)
    guest.vm.shot("desktop.png")
    say("logged in; waiting for the import")
    end = time.time() + 1800
    state = ""
    while time.time() < end:
        time.sleep(20)
        state = guest.marked(f"test -e {KEPT}/machine.nisse && echo waiting || echo gone; "
                             "systemctl is-failed nisse-import@$NAME.service")
        if state.startswith("gone") or "failed" in state.split():
            break
    facts["import_state"] = state
    guest.vm.put("/var/tmp/chromium_read.py", transfer_check.CHROMIUM_READ.encode())
    facts["app"] = guest.marked(f"rpm -q {transfer_check.APP} >/dev/null && echo yes") == "yes"
    if not facts["app"]:
        facts["dnf_journal"] = guest.marked(f"journalctl -b --no-pager | grep -E '{transfer_check.DNF_PARTIES}' | tail -25")
    facts["ssh_key"] = guest.marked("test -s /home/$NAME/.ssh/id_ed25519 && echo yes") == "yes"
    facts["ssh_private"] = guest.marked("stat -c '%a %U' /home/$NAME/.ssh/id_ed25519") == f"600 {guest.user}"
    facts["chromium_login"] = guest.marked("U python3 /var/tmp/chromium_read.py 2>&1") == "ana"
    facts["wallet_password"] = guest.marked("U secret-tool lookup service example.org username ana") == transfer_check.WALLET_SECRET
    facts["chromium_key"] = guest.marked("U secret-tool lookup application chromium") == transfer_check.CHROMIUM_KEY
    facts["kept_gone"] = guest.marked(f"ls -A {KEPT}") == ""
    facts["import_journal"] = guest.marked("journalctl -b -u nisse-import@$NAME.service --no-pager | tail -8")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--wizard-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--donor-dir", help="an installed disk with setup done, for machine A when there is no --file")
    ap.add_argument("--file", help="an export transfer_check.py made (machine-a.nisse)")
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms", help="a folder of RPMs to install first; without it the image's own")
    ap.add_argument("--explore", action="store_true", help="stop at the import page with a screenshot")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"setup_import_check: the work folder {args.work} is on a network drive; use a local one")
    if not args.explore and None in (PATH_FIELD, PASS_FIELD, IMPORT_BUTTON):
        sys.exit("setup_import_check: the import page's positions are not set yet; run with --explore first")
    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    facts = {}

    def say(text):
        print(text, flush=True)

    try:
        if args.file:
            blob = Path(args.file).read_bytes()
        elif args.explore:
            blob = b"not a real export"
        else:
            a = transfer_check.Machine(args.donor_dir, work / "a", args.rpms, args.mem)
            try:
                blob = transfer_check.machine_a(a, facts)
            finally:
                a.close()
        install = Path(args.wizard_dir)
        user, password = (install / "harness-login.txt").read_text().split()
        b = work / "b"
        b.mkdir(exist_ok=True)
        overlay = vmserver.make_overlay(install / "target.qcow2", b / "overlay.qcow2")
        (b / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())

        def start():
            return livevm.Vm(None, b, mem=args.mem, disks=[overlay], fresh_vars=False)

        vm = start()
        try:
            firstboot_check.login(vm, user, password)
            if args.rpms:
                firstboot_check.install_rpms(vm, args.rpms)
            vm.put("/var/tmp/m.nisse", blob)
            vm.run("chmod 644 /var/tmp/m.nisse; sync", 30)
            vm.close()              # a guest restart hangs under WHPX (N-307): power-cycle
            time.sleep(3)
            vm = start()
            guest = screen_check.Guest(vm, user, password)
            time.sleep(30)          # the setup is still starting when the console is ready
            if through_setup(guest, facts, args.explore, say):
                first_login(guest, facts, say)
        finally:
            vm.close()
    finally:
        (work / "facts.json").write_text(json.dumps(facts, indent=1))
    if args.explore:
        print(f"EXPLORED: the import page is in {work / 'b' / 'import-page.png'}")
        return 0
    problems = judge(facts)
    for p in problems:
        print("FAIL: " + p)
    if problems:
        return 1
    print("PASS: setup's own import page kept the file with its passphrase sealed and filled in the choice; setup finished; "
          "at the first login the app, the SSH key, the Chromium login and the passwords came over and the kept files are gone")
    return 0


if __name__ == "__main__":
    sys.exit(main())
