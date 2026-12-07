# SPDX-License-Identifier: GPL-2.0-or-later
"""N-515e: in a real live session of the ISO, the wallet is switched off for the live person and the first browser start opens
no wallet window.

KDE writes its own ~/.config/kwalletrc ([Migration] alreadyMigrated=true) at login, and nisse-live-desktop has to switch the wallet
off in that file too (a live run of 2026-12-06's ISO opened KWallet's setup wizard on the first Chromium start). wallet_check.py
--live runs the script on an installed disk, where KDE's file is not there yet, so it could not see that; this boots the ISO.
KWin is asked which windows have "wallet" in them and which have the page the browser was sent to.

    python tools/vm/wallet_live_check.py ISO WORK      (WORK: a local folder for the VM's files and the screenshot)
Exit 0 when it passed, 1 with the reasons otherwise.
"""
import configparser
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

PAGE = "loaded-page"
HTML = f"<!DOCTYPE html><html><head><title>{PAGE}</title></head><body><p>nisse</p></body></html>\n"
# Windows with TEXT in their title or class, as KWin's own search for them says (the same question as wallet_check.py).
MATCHES = ("busctl --user call org.kde.KWin /WindowsRunner org.kde.krunner1 Match s '{}' 2>&1 "
           "| awk '{{ if ($1 ~ /^a\\(/) print $2; else print \"ERR\" }}' | head -1")


def wallet_enabled(rc):
    """The Enabled key of the [Wallet] group of a kwalletrc: True, False, or None when it is not there."""
    cp = configparser.ConfigParser(interpolation=None, strict=False)
    cp.optionxform = str
    cp.read_string(rc)
    if not cp.has_option("Wallet", "Enabled"):
        return None
    return cp.get("Wallet", "Enabled").strip().lower() == "true"


def judge(facts):
    """What is wrong with a run, one line each; empty when it passed."""
    problems = []
    if wallet_enabled(facts.get("rc", "")) is not False:
        problems.append(f"the wallet is not switched off for the live person: ~/.config/kwalletrc is {facts.get('rc')!r}")
    if facts.get("boxes") != 0:
        problems.append(f"the browser's first start opened {facts.get('boxes')} wallet window(s)")
    if not (isinstance(facts.get("page"), int) and facts["page"] >= 1):
        problems.append(f"the page did not load in the browser ({facts.get('page')})")
    return problems


def count(vm, text):
    out = vm.sh(MATCHES.format(text), 30)[0]
    for line in out.splitlines():
        line = line.strip()
        if line.isdigit():
            return int(line)
        if line == "ERR":
            return "ERR"
    return "ERR"


def main(argv):
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 64
    import livevm
    iso, work = argv[1], Path(argv[2])
    work.mkdir(parents=True, exist_ok=True)
    vm = livevm.Vm(iso, work)
    facts = {}
    try:
        vm.login()
        vm.prepare_session()
        out = vm.sh("cat ~/.config/kwalletrc 2>&1", 20)[0]
        facts["rc"] = "\n".join(ln for ln in out.splitlines() if not ln.startswith(("cat ", ". /tmp/env.sh")) and "__D" not in ln)
        vm.put("/tmp/wallet-live.html", HTML.encode())
        vm.bg("chromium-browser --no-first-run file:///tmp/wallet-live.html")
        for _ in range(8):
            time.sleep(5)
            facts["page"], facts["boxes"] = count(vm, PAGE), count(vm, "wallet")
            if facts["boxes"] not in (0, "ERR"):
                break
        time.sleep(10)
        facts["page"], facts["boxes"] = count(vm, PAGE), count(vm, "wallet")
        vm.shot("wallet-live-browser.png")
    finally:
        vm.close()
    print(f"kwalletrc: {facts.get('rc')!r}; page windows {facts.get('page')}, wallet windows {facts.get('boxes')}")
    problems = judge(facts)
    for p in problems:
        print("FAIL: " + p)
    print("PASS: in the live session the wallet is off and the first browser start opened no wallet window" if not problems
          else f"FAIL: wallet_live_check ({len(problems)})")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
