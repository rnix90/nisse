# SPDX-License-Identifier: GPL-2.0-or-later
"""N-515d: Claude Code installs in a live session by itself, or says before downloading that there is not enough room.

Boots the live ISO with --mem of memory, installs the RPMs in --rpms (nisse-firstboot at least), and runs nisse-fetch-claude as
the live person, the way the Claude Code window runs it, recording how full the home folder got. Then opens the window and
takes a picture of it.

--expect fits (6 GB, as in the hand test of 2026-12-04): the install must finish with no step by hand and leave no cache behind.
--expect small (3 GB): the script must say in one sentence how much room it needs, exit 73 and download nothing.
"""
import argparse
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import vmserver  # noqa: E402

SENTENCE = re.compile(r"^Claude Code needs about \d+ MB of free space, and only \d+ MB is free\.$")
VERSION = re.compile(r"\d+\.\d+\.\d+")
FIRSTBOOT = re.compile(r"nisse-firstboot-0\.1-(\d+)\.")

# Runs in the guest as the live person: the install, and the most the home folder held meanwhile.
RUNNER = """#!/bin/sh
start=$(df -Pk "$HOME" | awk 'NR == 2 { print $3 }')
peak=$start
nisse-fetch-claude > /tmp/fetch.log 2>&1 &
pid=$!
while kill -0 "$pid" 2>/dev/null; do
    used=$(df -Pk "$HOME" | awk 'NR == 2 { print $3 }')
    [ "$used" -gt "$peak" ] && peak=$used
    sleep 1
done
wait "$pid"; rc=$?
echo "$start $peak" > /tmp/fetch.peak
echo "$rc" > /tmp/fetch.rc
"""


def judge(facts, expect):
    """What is wrong with a run, one line each; empty when it passed. EXPECT is fits or small."""
    if facts.get("broke"):
        return [f"the check broke off at {facts['broke']}"]
    problems = []

    def need(ok, problem):
        if not ok:
            problems.append(problem)

    found = FIRSTBOOT.search(facts.get("rpms") or "")
    need(found and int(found.group(1)) >= 4, f"the live system does not have nisse-firstboot 0.1-4 or later: {facts.get('rpms')!r}")
    need(facts.get("left") == 0, f"{facts.get('left')} cache folder(s) of the installer were left in /tmp")
    if expect == "fits":
        need(facts.get("rc") == 0, f"nisse-fetch-claude ended with {facts.get('rc')}; its last line: {facts.get('last')!r}")
        need(facts.get("status") == "installed", f"the status says {facts.get('status')!r}, not installed")
        need(bool(VERSION.search(facts.get("version") or "")), f"claude --version said {facts.get('version')!r}")
    else:
        need(facts.get("rc") == 73, f"nisse-fetch-claude ended with {facts.get('rc')}, not 73 (not enough room)")
        need(facts.get("status") == "no-room", f"the status says {facts.get('status')!r}, not no-room")
        need(bool(SENTENCE.match(facts.get("last") or "")), f"the last line is not the plain sentence: {facts.get('last')!r}")
        need(facts.get("downloaded_kb") == 0, f"{facts.get('downloaded_kb')} KB were downloaded although there was no room")
        need(not facts.get("version"), f"Claude Code is there although there was no room: {facts.get('version')!r}")
    return problems


def answer(console, key):
    """The answer marked @@KEY:...@@ in console text, stripped; None when it is not there. The serial console echoes the
    command first, and there the marker holds the unexpanded $( ... ), which this does not take for an answer."""
    found = re.search(r"@@" + re.escape(key) + r":([^$\r\n]*?)@@", console)
    return found.group(1).strip() if found else None


def ask(vm, key, cmd, timeout=60):
    """Run CMD in the guest and return what it printed, on one line ("" when nothing or when the marker was lost)."""
    text, _ = vm.run(f"echo \"@@{key}:$( ({cmd}) 2>&1 | tr '\\n' ' ')@@\"", timeout)
    return answer(text, key) or ""


def install_rpms(vm, folder, rpms):
    """Put RPMS from FOLDER in the live system."""
    server = firstboot_check.serve_folder(folder)
    try:
        url = f"http://10.0.2.2:{server.server_address[1]}"
        names = " ".join(f"'{r.name}'" for r in rpms)
        out, code = vm.run(f"mkdir -p /tmp/rpms && cd /tmp/rpms && for f in {names}; do curl -sSfO \"{url}/$f\" || break; done; "
                           "r=$?; cd ~; (exit $r)", 300)
    finally:
        server.shutdown()
    if code != 0:
        raise RuntimeError("the RPMs did not reach the guest:\n" + out[-600:])
    # sudo on the serial console eats the end marker typed after it (seen here, and in boards_check), so the install runs
    # detached with no terminal and leaves its exit code in a file
    vm.put("/tmp/rpmi.sh", b"cd /tmp/rpms && sudo -n rpm -Uvh --force *.rpm > /tmp/rpmi.log 2>&1; echo $? > /tmp/rpmi.rc\n")
    vm.run("nohup sh /tmp/rpmi.sh < /dev/null > /dev/null 2>&1 &", 30)
    code = ""
    for _ in range(60):
        code = ask(vm, "rc", "cat /tmp/rpmi.rc", 30)
        if code.isdigit():
            break
        time.sleep(5)
    if code != "0":
        raise RuntimeError(f"the RPMs did not install (exit {code!r}): " + ask(vm, "log", "tail -5 /tmp/rpmi.log", 30))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--iso", required=True)
    ap.add_argument("--work", required=True, help="a local folder for the screenshots")
    ap.add_argument("--rpms", help="a folder holding nisse-firstboot (and nisse-welcome) to install first; without it the image's own")
    ap.add_argument("--expect", choices=("fits", "small"), default="fits")
    ap.add_argument("--mem", type=int, default=6144)
    ap.add_argument("--minutes", type=int, default=30, help="how long the install may take")
    args = ap.parse_args(argv)
    # the installer's last line has an emoji, which a Windows console cannot print
    sys.stdout.reconfigure(errors="replace")
    if vmserver.is_network_path(args.work):
        sys.exit(f"live_claude_check: the work folder {args.work} is on a network drive; use a local one")
    rpms = []
    if args.rpms:
        rpms = sorted(Path(args.rpms).glob("nisse-firstboot-*.rpm")) + sorted(Path(args.rpms).glob("nisse-welcome-*.rpm"))
        if not rpms:
            sys.exit(f"live_claude_check: no nisse-firstboot RPM in {args.rpms}")
    facts = {}
    vm = livevm.Vm(args.iso, Path(args.work), mem=args.mem)
    try:
        stage = "boot"
        vm.login()
        vm.prepare_session()
        stage = "rpms"
        if rpms:
            install_rpms(vm, args.rpms, rpms)
        facts["rpms"] = ask(vm, "q", "rpm -q nisse-firstboot nisse-welcome", 30)
        print("installed:", facts["rpms"], flush=True)
        print("memory and room:", ask(vm, "room", "free -m | sed -n 2p; df -Pm ~ /tmp | tail -2", 30), flush=True)
        stage = "install"
        vm.put("/tmp/lcc.sh", RUNNER.encode())
        vm.sh("nohup sh /tmp/lcc.sh < /dev/null > /dev/null 2>&1 &", 30)
        end = time.time() + args.minutes * 60
        rc = ""
        while time.time() < end:
            rc = ask(vm, "rc", "cat /tmp/fetch.rc", 30)
            if rc.isdigit():
                break
            time.sleep(10)
        if not rc.isdigit():
            raise TimeoutError(f"the install did not end in {args.minutes} minutes")
        facts["rc"] = int(rc)
        facts["status"] = ask(vm, "st", "cat ~/.local/state/nisse/claude-fetch.status", 30)
        facts["last"] = ask(vm, "last", "grep -v '^ *$' /tmp/fetch.log | tail -1", 30)
        facts["version"] = ask(vm, "v", "[ -x ~/.local/bin/claude ] && ~/.local/bin/claude --version | head -1", 60)
        left = ask(vm, "left", "ls -d /tmp/nisse-claude-cache.* 2>/dev/null | wc -l", 30)
        facts["left"] = int(left) if left.isdigit() else left
        downloaded = ask(vm, "dl", "du -sk ~/.claude/downloads 2>/dev/null | cut -f1", 30)
        facts["downloaded_kb"] = int(downloaded) if downloaded.isdigit() else 0
        peak = ask(vm, "peak", "cat /tmp/fetch.peak", 30).split()
        print("the fetch said: " + ask(vm, "log", "grep -v '^ *$' /tmp/fetch.log | tail -4", 30)[:400], flush=True)
        print(f"nisse-fetch-claude: exit {facts['rc']}, status {facts['status']!r}, last line {facts['last']!r}", flush=True)
        if len(peak) == 2 and all(p.isdigit() for p in peak):
            print(f"home folder used: {int(peak[0]) // 1024} MB before, {int(peak[1]) // 1024} MB at most", flush=True)
        print(f"claude --version: {facts['version']!r}; installer cache folders left: {facts['left']}; "
              f"downloaded and kept: {facts['downloaded_kb']} KB", flush=True)
        stage = "window"
        vm.bg("nisse-welcome --claude")
        time.sleep(20)
        vm.shot("80-window.png")
    except Exception as e:  # noqa: BLE001 - a broken run is a failed check, said in words
        facts["broke"] = f"{stage} ({type(e).__name__}: {str(e)[:300]})"
    finally:
        vm.close()
    problems = judge(facts, args.expect)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print({"fits": "PASS: Claude Code installed in the live session by itself and left no cache behind",
           "small": "PASS: with too little room the live session said so in a sentence and downloaded nothing"}[args.expect])
    return 0


if __name__ == "__main__":
    sys.exit(main())
