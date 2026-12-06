# SPDX-License-Identifier: GPL-2.0-or-later
"""N-515e: on an installed disk, the first browser start of a new person opens no KWallet box, and the wallet is theirs.

Boots a copy of the test disk, installs --rpms, walks the first-boot setup, logs in (the person's first login) and starts the
browser as them. KWin is asked which windows have "wallet" in them (the setup wizard of the wallet service is one) and which
have the page the browser was sent to. The wallet must exist in KDE's Blowfish format and be open, a saved secret must
survive a sign-out and a sign-in, and the second login must open no box either.

--control takes the wallet default away and starts the browser (what it does is reported), then opens a wallet window on purpose: the check must see it.
--live runs the live session's script (which switches the wallet off for the live person) and starts the browser.
"""
import argparse
import configparser
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import screen_check  # noqa: E402
import update_check  # noqa: E402
import vmserver  # noqa: E402

DEFAULT = {"Enabled": "true", "First Use": "false", "Use One Wallet": "true", "Default Wallet": "kdewallet", "Close When Idle": "false"}
# The third byte of a wallet file says how it is encrypted (kwalletbackend's backendpersisthandler.cpp): 0 Blowfish ECB (the
# old form), 1 3DES, 2 GnuPG, 3 Blowfish CBC (what KDE writes now). Only a Blowfish wallet opens with the login password.
BLOWFISH = (0, 3)
SECRET = "nisse-secret"
PAGE = "loaded-page"

# Windows with TEXT in their title or class, as KWin's own search for them says.
GUEST = r"""matches() { U busctl --user call org.kde.KWin /WindowsRunner org.kde.krunner1 Match s "$1" 2>&1 | awk '{ if ($1 ~ /^a\(/) print $2; else print "ERR" }' | head -1; }
BROWSER=$(command -v chromium-browser chromium 2>/dev/null | head -1)
KW() { U busctl --user call org.kde.kwalletd6 /modules/kwalletd6 org.kde.KWallet "$@" 2>&1; }
handle() { KW open sxs kdewallet 0 nisse-check | awk '{ if ($1 == "i") print $2; else print "ERR" }'; }
"""
# What an application does: open the wallet, make a folder, write an entry; and read it again later.
WRITE = GUEST + """h=$(handle); echo "handle $h"
KW createFolder iss "$h" Passwords nisse-check
KW writePassword issss "$h" Passwords nisse-check %s nisse-check"""
READ = GUEST + """h=$(handle)
KW readPassword isss "$h" Passwords nisse-check nisse-check | sed -n 's/^s "\\(.*\\)"$/\\1/p'"""


def judge(facts, mode):
    """What is wrong with a run, one line each; empty when it passed. MODE is installed, control or live."""
    if facts.get("broke"):
        return [f"the check broke off at {facts['broke']}"]
    problems = []

    def need(ok, problem):
        if not ok:
            problems.append(problem)

    need(facts.get("login") == "user", f"the first login did not reach a desktop: {facts.get('login')}")
    if mode == "password":
        return problems         # what happened is reported, not judged
    if mode == "control":
        need(isinstance(facts.get("boxes"), int) and facts["boxes"] >= 1,
             "a wallet window was opened on purpose and the check did not see it: it cannot see a box")
        return problems
    if mode == "live":
        need("Enabled=false" in facts.get("live_rc", ""), f"the live script did not switch the wallet off: {facts.get('live_rc')!r}")
    else:
        need(facts.get("default"), "the wallet default is not the one nisse ships")
    need(facts.get("boxes") == 0, f"the browser's first start opened {facts.get('boxes')} wallet window(s)")
    need(isinstance(facts.get("page"), int) and facts["page"] >= 1, "the page did not load in the browser")
    if mode == "live":
        return problems
    need(facts.get("open"), "the wallet is not open after the browser started")
    header = facts.get("header") or []
    need(len(header) == 4 and header[2] in BLOWFISH, f"the wallet is not in KDE's Blowfish format: {header}")
    need(facts.get("secret") == SECRET, f"a secret saved in the wallet was not read back at once: {facts.get('secret')!r}")
    need(facts.get("second_login") == "user", f"the second login did not reach a desktop: {facts.get('second_login')}")
    need(facts.get("second_boxes") == 0, f"after the second login {facts.get('second_boxes')} wallet window(s) opened")
    need(facts.get("second_secret") == SECRET, f"the secret did not survive a sign-out and a sign-in: {facts.get('second_secret')!r}")
    return problems


def count(guest, text):
    said = guest.marked(GUEST + f"matches '{text}'").strip()
    return int(said) if said.isdigit() else said


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the overlay and the screenshots")
    ap.add_argument("--rpms", help="a folder of RPMs to install in the guest first")
    ap.add_argument("--control", action="store_true", help="take the wallet default away: the box must appear")
    ap.add_argument("--password-change", action="store_true", help="change the person's password, sign in with it and report what the wallet does")
    ap.add_argument("--live", action="store_true", help="run the live session's script before the browser")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    mode = "control" if args.control else "live" if args.live else "password" if args.password_change else "installed"
    if vmserver.is_network_path(args.work):
        sys.exit(f"wallet_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    facts = {"user": user, "steps": []}
    machine = {}

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)

    def say(text):
        print(text, flush=True)

    def setup():
        screen_check.walk(machine["guest"], facts, say)

    def login():
        screen_check.log_in(machine["guest"], facts)

    def browser():
        guest = machine["guest"]
        shipped = guest.marked("cat /etc/xdg/kwalletrc 2>/dev/null")
        parsed = configparser.ConfigParser()
        parsed.optionxform = str
        try:
            parsed.read_string(shipped)
            facts["default"] = parsed.has_section("Wallet") and dict(parsed["Wallet"]) == DEFAULT
        except configparser.Error:
            facts["default"] = False
        say(f"the wallet default in place: {facts['default']}")
        if mode == "control":
            guest.run("mv /etc/xdg/kwalletrc /etc/xdg/kwalletrc.off")
            facts["default"] = False
        if mode == "live":
            guest.run('U env NISSE_CMDLINE="ro quiet rd.live.image" /usr/libexec/nisse/nisse-live-desktop')
            facts["live_rc"] = guest.marked("cat /home/$NAME/.config/kwalletrc 2>&1")
        guest.run(GUEST + f"""[ -n "$BROWSER" ] || {{ echo 'no browser'; exit 1; }}
U env XDG_CURRENT_DESKTOP=KDE KDE_SESSION_VERSION=6 sh -c "$BROWSER --ozone-platform=wayland --user-data-dir=/tmp/wallet-profile --no-first-run --no-default-browser-check 'data:text/html,<title>{PAGE}</title>hello' >/tmp/browser.log 2>&1 &" """)
        for _ in range(18):
            time.sleep(5)
            facts["page"] = count(guest, PAGE)
            facts["boxes"] = count(guest, "wallet")
            if facts["page"] not in (0, "ERR") or facts["boxes"] not in (0, "ERR"):
                break
        time.sleep(10)
        facts["page"] = count(guest, PAGE)
        facts["boxes"] = count(guest, "wallet")
        machine["vm"].shot("70-browser.png")
        say("browser: " + " | ".join(guest.marked("tail -c 300 /tmp/browser.log; pgrep -c -f wallet-profile || true").splitlines())[-400:])
        say(f"windows: page {facts['page']}, wallet {facts['boxes']}")
        if mode == "control":
            # what the first browser start did with no wallet default (a finding, not a pass or fail), then a wallet window opened on
            # purpose (a wallet that does not exist asks for a password): the check must see that one
            facts["bare"] = {"page": facts["page"], "boxes": facts["boxes"]}
            say(f"without the wallet default: {facts['bare']}")
            guest.run(GUEST + "U timeout 25 busctl --user call org.kde.kwalletd6 /modules/kwalletd6 org.kde.KWallet open sxs nisse-seen 0 nisse-check >/dev/null 2>&1 &")
            time.sleep(12)
            facts["boxes"] = count(guest, "wallet")
            machine["vm"].shot("72-seen.png")
        say("the desktop session says: " + " ".join(guest.marked("tr '\\0' '\\n' < /proc/$(pgrep -u $NAME -x plasmashell | head -1)/environ | grep -E '^(XDG_CURRENT_DESKTOP|KDE_SESSION_VERSION)='").split()))

    def wallet():
        guest = machine["guest"]
        facts["open"] = "true" in guest.marked("U busctl --user call org.kde.kwalletd6 /modules/kwalletd6 org.kde.KWallet isOpen s kdewallet 2>&1")
        raw = guest.marked("od -An -tu1 -j12 -N4 /home/$NAME/.local/share/kwalletd/kdewallet.kwl 2>&1").split()
        facts["header"] = [int(x) for x in raw] if len(raw) == 4 and all(x.isdigit() for x in raw) else raw
        say("saved: " + " | ".join(guest.marked(WRITE % SECRET).splitlines()))
        facts["secret"] = guest.marked(READ)
        say(f"wallet open {facts['open']}, header {facts['header']}, secret read back {facts['secret']!r}")

    def password_change():
        guest = machine["guest"]
        say("saved: " + " | ".join(guest.marked(WRITE % SECRET).splitlines()))
        changed = password + "7"
        machine["vm"].put("/tmp/np", f"{user}:{changed}\n".encode())
        guest.run("chpasswd < /tmp/np; rm -f /tmp/np")
        guest.password = changed
        update_check.sign_out(guest)
        facts["after_change"] = update_check.sign_in(guest)
        say(f"signed in with the new password: {facts['after_change']}")
        guest.run(GUEST + "U timeout 25 busctl --user call org.kde.kwalletd6 /modules/kwalletd6 org.kde.KWallet open sxs kdewallet 0 nisse-check >/tmp/reopen.out 2>&1 &")
        time.sleep(12)
        facts["boxes"] = count(guest, "wallet")
        machine["vm"].shot("73-new-password.png")
        facts["reopen"] = guest.marked("cat /tmp/reopen.out")
        say(f"after the password change: wallet windows {facts['boxes']}, reopening says {facts['reopen']!r}")

    def second_login():
        guest = machine["guest"]
        update_check.sign_out(guest)
        facts["second_login"] = update_check.sign_in(guest)
        time.sleep(10)
        facts["second_secret"] = guest.marked(READ)
        time.sleep(5)
        facts["second_boxes"] = count(guest, "wallet")
        machine["vm"].shot("71-second.png")
        say(f"second login {facts['second_login']}, wallet windows {facts['second_boxes']}, secret {facts['second_secret']!r}")

    machine["vm"] = start()
    try:
        if args.rpms:
            firstboot_check.login(machine["vm"], user, password)
            firstboot_check.install_rpms(machine["vm"], args.rpms)
            machine["vm"].close()
            time.sleep(3)
            machine["vm"] = start()
        machine["guest"] = screen_check.Guest(machine["vm"], user, password)
        time.sleep(30)                          # the setup is still starting when the console is ready
        steps = [("setup", setup), ("login", login), ("browser", browser)]
        if mode == "installed":
            steps += [("wallet", wallet), ("second login", second_login)]
        if mode == "password":
            steps = steps[:2] + [("password change", password_change)]
        stages = [(name, do, screen_check.PASSED.get(name, lambda facts: True)) for name, do in steps]
        screen_check.run_stages(stages, facts, say)
        facts["login"] = (facts.get("login") or {}).get("Class")
    finally:
        machine["vm"].close()
    problems = judge(facts, mode)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print({"control": "PASS: a wallet window opened on purpose is seen, so the check can see a box",
           "password": "DONE: what the wallet does after a password change is in the lines above and the picture 73-new-password.png",
           "live": "PASS: the live script switched the wallet off and the browser opened no wallet box and loaded its page",
           "installed": "PASS: a new person's first browser start opened no wallet box and loaded its page; the wallet was made in "
                        "KDE's Blowfish format from the login password, a saved secret survived a sign-out and a sign-in, and "
                        "the second login opened no box"}[mode])
    return 0


if __name__ == "__main__":
    sys.exit(main())
