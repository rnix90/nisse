#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-704: the quiet updater on an installed disk, with the real timers' services, safe-apply, the health check and the
watchdog.

    python tools/vm/autoupdate_check.py --install-dir DIR --work W --rpms FOLDER --repos probe-repos.tgz

The guest updates only from the probe repositories (tests/e2e/data/make_probe_repos.sh): probe 2.0 and probe 4.0 (whose
own health check always fails), each published under a security advisory, so the run is quick and the same every time.
In order: the panel writes its idle file after a minute untouched and removes it when the pointer moves; the daily count
sees the security update; a tick while the person is busy applies nothing; a tick while they are idle applies it, and the
next start verifies it; then, with nobody logged in, the broken one is applied, fails its health check after the next
start, and the watchdog rolls it back. Short waits by drop-ins (idle 60 s, the countdown 20 s, the health deadline 40 s);
the real ones are in the shell tests. Exit 0 when all pass.
"""
import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import tools_check  # noqa: E402
import vmserver  # noqa: E402

DROPINS = {
    "/etc/systemd/system/nisse-update-watchdog.service.d/e2e.conf": "[Service]\nEnvironment=NISSE_COUNTDOWN=20\n",
    "/etc/systemd/system/nisse-health-check.service.d/e2e.conf":
        "[Service]\nExecStart=\nExecStart=/usr/bin/nisse-health-check run --deadline 40\n",
    "/etc/systemd/system/nisse-auto-update.service.d/e2e.conf": "[Service]\nEnvironment=NISSE_IDLE_SECONDS=60\n",
}


def repo_file(name):
    return f"[e2e]\nname=nisse e2e probe\nbaseurl=file:///var/lib/e2e/repo-{name}\ngpgcheck=0\nenabled=1\n"


def judge(facts):
    problems = []

    def need(ok, text):
        if not ok:
            problems.append(text)

    need(facts.get("idle_written") is True, "the panel did not write its idle file after a minute untouched")
    need(facts.get("idle_cleared") is True, "the panel's idle file stayed after the person came back")
    need(facts.get("counted") == "security=1 other=0", f"the daily count was wrong: {facts.get('counted')}")
    need(facts.get("busy_skipped") is True, "the security update went in while the person was busy")
    applied = facts.get("applied") or {}
    need(applied.get("probe") == "2.0" and applied.get("state") == "pending-verify",
         f"the security update was not applied while the person was idle: {applied}")
    verified = facts.get("verified") or {}
    need(verified.get("state") == "idle" and verified.get("last") == "verified", f"the update was not verified at the next start: {verified}")
    broken = facts.get("broken_applied") or {}
    need(broken.get("probe") == "4.0" and broken.get("state") == "pending-verify",
         f"the broken security update was not applied with nobody logged in: {broken}")
    need(facts.get("guest_rebooted") is True, "the watchdog did not start a rollback after the failed health check")
    back = facts.get("rolled_back") or {}
    need(back.get("probe") == "2.0" and back.get("last") == "rolled-back", f"the broken update was not rolled back: {back}")
    return problems


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms", required=True)
    ap.add_argument("--repos", required=True, help="probe-repos.tgz from tests/e2e/data/make_probe_repos.sh")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"autoupdate_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)

    facts = {}
    vm = start()

    def power_cycle():
        nonlocal vm
        vm.run("S sync", 60)
        vm.close()
        time.sleep(3)
        vm = start()
        firstboot_check.login(vm, user, password)
        return tools_check.Guest(vm)

    def probe(g):
        return g.marked("cat /usr/share/nisse-e2e/version 2>/dev/null")

    def state(g, key):
        return g.marked(f"sed -n 's/^{key}=//p' /var/lib/nisse/update/state 2>/dev/null | tail -1")

    try:
        firstboot_check.login(vm, user, password)
        firstboot_check.install_rpms(vm, args.rpms)
        g = tools_check.Guest(vm)
        vm.put("/tmp/probe-repos.tgz", Path(args.repos).read_bytes())
        vm.put("/var/tmp/e2e-good.repo", repo_file("sec-good").encode())
        vm.put("/var/tmp/e2e-broken.repo", repo_file("sec-broken").encode())
        for i, (path, text) in enumerate(DROPINS.items()):
            vm.put(f"/tmp/dropin{i}.conf", text.encode())
            g.sh(f"S mkdir -p {Path(path).parent.as_posix()}; S cp /tmp/dropin{i}.conf {path}")
        # only the probe repositories: the run must not pull Fedora's real updates
        g.sh("for r in $(dnf repolist --enabled -q 2>/dev/null | awk 'NR > 1 {print $1}'); do S dnf config-manager setopt $r.enabled=0 "
             ">/dev/null 2>&1; done; S mkdir -p /var/lib/e2e; S tar -C /var/lib/e2e -xzf /tmp/probe-repos.tgz; "
             "S cp /var/tmp/e2e-good.repo /etc/yum.repos.d/e2e.repo; S dnf install -y /var/lib/e2e/probe-1.0.rpm >/dev/null 2>&1; "
             "S touch /etc/nisse-setup-done; S systemctl daemon-reload", 900)
        facts["repos"] = g.marked("dnf repolist --enabled -q 2>&1 | tail -3")
        g = power_cycle()
        time.sleep(20)
        tools_check.log_in_graphically(vm, password)
        vm.prepare_session()
        g = tools_check.Guest(vm)

        # the panel's idle file: written after a minute untouched, gone when the pointer moves
        idle_file = "/run/user/$(id -u)/nisse/idle-since"
        time.sleep(100)
        facts["idle_written"] = g.marked(f"test -s {idle_file} && echo yes || echo no") == "yes"
        g.sh("nisse-screen observe >/dev/null; nisse-screen act move 300 300 >/dev/null; sleep 3")
        facts["idle_cleared"] = g.marked(f"test -e {idle_file} && echo there || echo gone") == "gone"

        # the daily count, then a tick while the person is busy
        g.sh("S systemctl start nisse-update-check.service", 600)
        counted = g.marked("cat /var/lib/nisse/update/available")
        facts["counted"] = " ".join(line for line in counted.splitlines() if not line.startswith("checked-at"))
        g.sh("nisse-screen observe >/dev/null; nisse-screen act move 320 320 >/dev/null; S systemctl start nisse-auto-update.service", 600)
        facts["busy_skipped"] = probe(g) == "1.0" and "in use" in g.marked(
            "journalctl -b -u nisse-auto-update.service --no-pager | tail -5")

        # a tick while the person is idle: safe-apply, verified at the next start
        time.sleep(100)
        g.sh("S systemctl start nisse-auto-update.service", 1200)
        facts["applied"] = {"probe": probe(g), "state": state(g, "state")}
        facts["auto_journal"] = g.marked("journalctl -b -u nisse-auto-update.service --no-pager | tail -8")
        g = power_cycle()
        for _ in range(24):
            if state(g, "state") != "pending-verify":
                break
            time.sleep(10)
        facts["verified"] = {"state": state(g, "state"), "last": state(g, "last")}

        # nobody logged in (a text login is not a desktop in use): the broken security update goes in, fails its health
        # check after the next start, and the watchdog rolls it back
        # /var/tmp: /tmp does not survive the power cycle
        facts["sessions_at_login_screen"] = g.marked("for s in $(loginctl list-sessions --no-legend | awk '{print $1}'); do "
                                                     "loginctl show-session $s -p Type -p Class -p Name --value | tr '\\n' ' '; echo; done")
        g.sh("S cp /var/tmp/e2e-broken.repo /etc/yum.repos.d/e2e.repo; S systemctl start nisse-update-check.service", 600)
        facts["broken_counted"] = g.marked("cat /var/lib/nisse/update/available")
        g.sh("S systemctl start nisse-auto-update.service", 1200)
        facts["broken_applied"] = {"probe": probe(g), "state": state(g, "state")}
        facts["broken_journal"] = g.marked("journalctl -b -u nisse-auto-update.service --no-pager | tail -6")
        vm.run("S sync", 60)
        vm.close()
        time.sleep(3)
        vm = start()
        try:
            vm.expect("Restarting system", 900)
            facts["guest_rebooted"] = True
        except Exception as e:  # noqa: BLE001 - the judge names it
            facts["guest_rebooted"] = False
            facts["reboot_error"] = repr(e)
        vm.close()
        time.sleep(3)
        vm = start()
        firstboot_check.login(vm, user, password)
        g = tools_check.Guest(vm)
        facts["rolled_back"] = {"probe": probe(g), "last": state(g, "last")}
        facts["state_after"] = g.marked("cat /var/lib/nisse/update/state")
    finally:
        (work / "facts.json").write_text(json.dumps(facts, indent=1))
        vm.close()
    problems = judge(facts)
    for p in problems:
        print("FAIL: " + p)
    if problems:
        return 1
    print("PASS: the quiet updater on a real machine: the panel's idle file, the daily count, no update while the person was "
          "busy, the security update applied while they were idle and verified at the next start, and a broken one applied "
          "with nobody logged in, failed its health check and rolled back by the watchdog")
    return 0


if __name__ == "__main__":
    sys.exit(main())
