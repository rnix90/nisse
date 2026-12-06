# SPDX-License-Identifier: GPL-2.0-or-later
"""N-308a: on an installed disk, take Fedora's current updates with nisse-apply-updates, Qt and Plasma apart.

Boots a copy of the test disk, installs --rpms, walks setup, logs in and runs the real update (a couple of gigabytes from
Fedora's mirrors). Then a power cycle: the health check must verify the update, the login screen must still take the
typed password after sign-outs (the patched keyboard), nisse's programs must still load, and a second run must be a
no-op although Fedora goes on offering what is held back.
"""
import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import screen_check  # noqa: E402
import vmserver  # noqa: E402

KEPT = ("qt6-qtbase", "plasma-workspace", "plasma-keyboard")
MOVED = ("systemd", "openssl-libs", "kernel")
LOGINS = 6
LOG = "/var/log/nisse-update-check.log"

VERSIONS = "for p in %s; do echo \"$p $(rpm -q --qf '%%{VERSION}-%%{RELEASE}' $p)\"; done\necho \"kernel $(uname -r)\"" % " ".join(
    KEPT + MOVED[:-1])
FAILED = "systemctl --failed --no-legend --plain | awk '{print $1}'"
LIBRARIES = "for b in nisse-panel nisse-setup nisse-welcome; do ldd -r /usr/bin/$b 2>&1 | grep -E 'not found|undefined symbol' | head -3 | sed \"s|^|$b:|\"; done"
SNAPSHOTS = "snapper --no-dbus -c root list --columns number | grep -c '^ *[0-9]'"


def judge(facts):
    """What is wrong with a run, one line each; empty when it passed."""
    if facts.get("broke"):
        return [f"the check broke off at {facts['broke']}"]
    problems = []

    def need(ok, problem):
        if not ok:
            problems.append(problem)

    def said(key, *wanted):
        text = facts.get(key, "")
        return all(w in text.split("\n") if "=" in w else w in text for w in wanted)

    before, after = facts.get("before", {}), facts.get("after", {})
    need(said("run", "update applied", "rc=0"), f"the update did not go through: {facts.get('run', 'no output')[-300:]}")
    need(said("pending", "state=pending-verify"), f"after the run the update was not waiting to be verified: {facts.get('pending')}")
    need(said("status", "state=idle", "last=verified"), f"after the restart the update was not verified: {facts.get('status')}")
    need(before.get("plasma-keyboard", "").endswith(".nisse1"), "the disk had no patched keyboard to begin with")
    for name in KEPT:
        need(before.get(name) and after.get(name) == before.get(name),
             f"{name} did not stay: {before.get(name)} then {after.get(name)}")
    for name in MOVED:
        need(before.get(name) and after.get(name) and after[name] != before[name],
             f"{name} was not updated: {before.get(name)} then {after.get(name)}")
    new = sorted(set(facts.get("failed_after", ["not read"])) - set(facts.get("failed_before", [])))
    need(not new, f"units failing since the update: {' '.join(new)}")
    need(facts.get("libraries") == "", f"nisse's programs no longer load: {facts.get('libraries', 'not looked at')}")
    need(facts.get("panel"), "the panel was not running after the update")
    need(facts.get("logins") == ["user"] * LOGINS,
         f"the login screen did not take the typed password every time: {facts.get('logins')}")
    need(said("second", "nothing to update", "rc=0"), f"a second run was not a no-op: {facts.get('second', 'no output')[-300:]}")
    need(said("second_status", "state=idle", "last=nothing-to-do"), f"after the second run: {facts.get('second_status')}")
    snapshots = facts.get("snapshots") or [None, ""]
    need(snapshots[0] == snapshots[1], f"the no-op run changed the number of snapshots: {snapshots}")
    return problems


def lines(guest, script, timeout=300):
    return [line.strip() for line in guest.marked(script, timeout).splitlines() if line.strip()]


def versions(guest):
    return dict(line.split(" ", 1) for line in lines(guest, VERSIONS) if " " in line)


def update(guest, name, minutes, say):
    """nisse-apply-updates run, away from the console, which a long command would leave unusable."""
    log = f"{LOG}.{name}"
    guest.run(f"nohup setsid sh -c 'nisse-apply-updates run >{log} 2>&1; echo rc=$? >>{log}' </dev/null >/dev/null 2>&1 &")
    end = time.time() + minutes * 60
    while time.time() < end:
        time.sleep(60)
        text = guest.marked(f"grep -a '^rc=' {log} || echo \"still running: $(tail -c 200 {log} | tail -1)\"; df -h / | tail -1", 120)
        say(f"update ({name}): {text.splitlines()[0][:150]}")
        if text.startswith("rc="):
            break
    return guest.marked(f"tail -c 3000 {log}")


def sign_in(guest):
    guest.screen("observe")
    guest.screen("act click 640 400")        # the clock gives way to the password box
    time.sleep(3)
    guest.screen("observe")
    guest.type_password()
    time.sleep(30)
    return guest.active().get("Class", "none")


def sign_out(guest):
    guest.run("U qdbus-qt6 org.kde.Shutdown /Shutdown logout")
    for _ in range(12):
        time.sleep(5)
        if guest.active().get("Class") == "greeter":
            break
    time.sleep(10)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the overlay and the screenshots")
    ap.add_argument("--rpms", help="a folder of RPMs to install in the guest first")
    ap.add_argument("--mem", type=int, default=6144)
    ap.add_argument("--minutes", type=int, default=75, help="the longest the update may take")
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"update_check: the work folder {args.work} is on a network drive; use a local one")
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

    def power_cycle():
        machine["guest"].run("sync; systemd-run --on-active=15 systemctl poweroff")     # after the console has answered
        time.sleep(45)
        machine["vm"].close()          # a guest restart hangs under WHPX (N-307): power-cycle
        time.sleep(3)
        machine["vm"] = start()
        machine["guest"] = screen_check.Guest(machine["vm"], user, password)

    def setup():
        screen_check.walk(machine["guest"], facts, say)

    def login():
        screen_check.log_in(machine["guest"], facts)

    def take_the_update():
        guest = machine["guest"]
        facts["before"] = versions(guest)
        facts["failed_before"] = lines(guest, FAILED)
        say(f"before: {facts['before']}")
        facts["run"] = update(guest, "first", args.minutes, say)
        facts["pending"] = guest.marked("nisse-apply-updates status")
        machine["vm"].shot("40-updated.png")

    def verify():
        power_cycle()
        guest = machine["guest"]
        for _ in range(24):
            time.sleep(20)
            facts["status"] = guest.marked("nisse-apply-updates status")
            if "pending-verify" not in facts["status"]:
                break
        say(f"after the restart: {' '.join(facts['status'].split())}")
        say(f"health: {' '.join(guest.marked('nisse-health-check status').split())}")
        facts["after"] = versions(guest)
        say(f"after: {facts['after']}")
        facts["libraries"] = guest.marked(LIBRARIES).strip()

    def sign_ins():
        guest = machine["guest"]
        facts["logins"] = []
        machine["vm"].shot("50-greeter.png")
        for number in range(LOGINS):
            if number:
                sign_out(guest)
            facts["logins"].append(sign_in(guest))
            say(f"sign-in {number + 1}: {facts['logins'][-1]}")
            if facts["logins"][-1] != "user":
                machine["vm"].shot(f"51-sign-in-{number + 1}.png")
                break
        time.sleep(15)
        machine["vm"].shot("52-desktop.png")
        facts["panel"] = bool(guest.marked("pgrep -x nisse-panel || true").strip())
        facts["failed_after"] = lines(guest, FAILED)

    def second_run():
        guest = machine["guest"]
        count = guest.marked(SNAPSHOTS).strip()
        facts["second"] = update(guest, "second", 15, say)
        facts["second_status"] = guest.marked("nisse-apply-updates status")
        facts["snapshots"] = [count, guest.marked(SNAPSHOTS).strip()]
        facts["still_offered"] = guest.marked("dnf -q repoquery --upgrades --qf '%{name}\\n' 2>/dev/null | sort -u | wc -l").strip()
        say(f"still offered and held back: {facts['still_offered']}; snapshots {facts['snapshots']}")
        say("Discover's list: " + guest.marked("pkcon refresh force >/dev/null 2>&1; pkcon -p get-updates 2>&1 | tail -4", 900))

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
        stages = [(name, do, screen_check.PASSED.get(name, lambda facts: True)) for name, do in (
            ("setup", setup), ("login", login), ("update", take_the_update), ("verify", verify),
            ("sign-ins", sign_ins), ("second run", second_run))]
        screen_check.run_stages(stages, facts, say)
    finally:
        machine["vm"].close()
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print(f"PASS: nisse-apply-updates took Fedora's updates ({', '.join(f'{n} {facts['after'][n]}' for n in MOVED)}), Qt, Plasma "
          f"and the patched keyboard stayed, the update was verified after the restart, the login screen took the typed password "
          f"{LOGINS} times of {LOGINS}, and a second run changed nothing")
    return 0


if __name__ == "__main__":
    sys.exit(main())
