#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-801: the fault-injection framework. Scenarios run on a throwaway copy of an installed disk, one fresh overlay each.

    python tools/vm/faults.py run --install-dir DIR --work W [--rpms FOLDER] [--assets FOLDER] SCENARIO.toml...
    python tools/vm/faults.py check SCENARIO.toml...          (read and check the files only, no machine)

A scenario is a TOML file:

    name = "file-survives-power-cycle"          (a-z, 0-9 and -)
    description = "One sentence."
    smbios = "type=1,manufacturer=..."           (optional) the machine's hardware identity, QEMU's -smbios
    expect = "pass"                             (or "fail": a deliberate failure, which the report must show as failed)

    [[step]]                                    each step is exactly one of:
    run = "COMMAND"                             a shell command in the guest's console session (S runs as root); then
      rc = 0                                      the exit status wanted (default 0)
      output = "TEXT"                             text the output must contain
      timeout = 120                               seconds
    wait = "COMMAND"                            the command again and again until it exits 0 (timeout, every: seconds)
    put = "/guest/path"  text = "..."           a file into the guest
      or  asset = "NAME"                          the file NAME from the --assets folder (binary files)
    power_cycle = true                          a hard reset (a guest's own reboot hangs under WHPX), then the console login
      login = false  settle = 90                  or no login: the boot is left alone for settle seconds (a boot meant to fail)
    guest_restart = true                        wait for the guest to restart by itself (a rollback, say), then the login
    graphical_login = true                      log in on the desktop too
    network = "off" or "on"                     pull the virtual network cable out, or put it back (power_cycle takes
                                                offline = true to start the boot without it)

A step that fails stops the scenario; the report (report.md and report.json in the work folder) gives each scenario's
result, whether that was the result expected, its time, and the failing step with why. Exit 0 when every scenario ended as
expected.
"""
import argparse
import json
import re
import sys
import time
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

KINDS = ("run", "wait", "put", "power_cycle", "guest_restart", "graphical_login", "network")
OPTIONS = {"run": {"rc", "output", "timeout"}, "wait": {"timeout", "every"}, "put": {"text", "asset"}, "power_cycle": {"login", "settle", "offline"},
           "guest_restart": {"timeout"}, "graphical_login": set(), "network": set()}


class ScenarioError(Exception):
    pass


@dataclass
class Scenario:
    name: str
    description: str
    expect: str
    steps: list = field(default_factory=list)
    path: str = ""
    # the machine's hardware identity, QEMU's -smbios (N-807); None: QEMU's own
    smbios: str | None = None


def load(path):
    """Reads and checks one scenario file."""
    path = Path(path)
    try:
        data = tomllib.loads(path.read_text())
    except (OSError, tomllib.TOMLDecodeError) as e:
        raise ScenarioError(f"{path.name}: cannot be read: {e}") from e
    name = data.get("name", "")
    if not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,59}", str(name)):
        raise ScenarioError(f"{path.name}: the name {name!r} is not a-z, 0-9 and -")
    if not data.get("description"):
        raise ScenarioError(f"{path.name}: no description")
    expect = data.get("expect", "pass")
    if expect not in ("pass", "fail"):
        raise ScenarioError(f"{path.name}: expect is {expect!r}, not pass or fail")
    steps = data.get("step", [])
    if not steps:
        raise ScenarioError(f"{path.name}: no steps")
    for i, step in enumerate(steps, 1):
        kinds = [k for k in step if k in KINDS]
        unknown = [k for k in step if k not in KINDS and not any(k in OPTIONS[x] for x in KINDS)]
        if unknown:
            raise ScenarioError(f"{path.name}: step {i} has {', '.join(unknown)}, which is not a step or an option")
        if len(kinds) != 1:
            raise ScenarioError(f"{path.name}: step {i} must be exactly one kind of step ({', '.join(KINDS)})")
        extra = [k for k in step if k != kinds[0] and k not in OPTIONS[kinds[0]]]
        if extra:
            raise ScenarioError(f"{path.name}: step {i} ({kinds[0]}) does not take {', '.join(extra)}")
        if "text" in step and "asset" in step:
            raise ScenarioError(f"{path.name}: step {i} (put) takes text or an asset, not both")
        if "network" in kinds and step["network"] not in ("on", "off"):
            raise ScenarioError(f"{path.name}: step {i}: network is \"on\" or \"off\", not {step['network']!r}")
    smbios = data.get("smbios")
    if smbios is not None and not (isinstance(smbios, str) and smbios.startswith("type=")):
        raise ScenarioError(f"{path.name}: smbios is QEMU's -smbios text, such as \"type=1,manufacturer=...\"")
    return Scenario(name, data["description"], expect, steps, str(path), smbios)


# After every login: no pager, so nothing reads the console's typed-ahead input (systemctl's pager ate the first letters of
# the marker line in the second VM run).
QUIET_SHELL = "export SYSTEMD_PAGER=cat PAGER=cat SYSTEMD_COLORS=0"


def clean(raw, command):
    """A command's output as the serial console gives it, without the echoed command line, the prompt and the harness's
    exit-status marker."""
    lines = raw.replace("\r", "").split("\n")
    if lines and lines[0].strip() == command.strip():
        lines = lines[1:]
    kept = []
    for line in lines:
        # output with no final newline shares its line with the next prompt and the marker: keep what comes before them
        line = re.sub(r"\[[^\]]*\]\$ .*$", "", line)
        line = re.sub(r"__D\d+__\S*", "", line)
        if line.strip():
            kept.append(line)
    return "\n".join(kept).strip()


def describe(step):
    kind = next(k for k in step if k in KINDS)
    value = step[kind]
    return kind if value is True else f"{kind} {value}"


# the repository's own helpers: the scenario drivers, and the stand-in model beside this harness
REPO_ASSETS = (Path(__file__).resolve().parent / "faults" / "assets", Path(__file__).resolve().parent)


def remove_overlays(folder):
    """Deletes a scenario's throwaway disks. QEMU on Windows may hold one for a moment after the machine closes: retried
    a few times, then left (a failed cleanup must never stop the run)."""
    for overlay in Path(folder).glob("*.qcow2"):
        for _ in range(10):
            try:
                overlay.unlink(missing_ok=True)
                break
            except OSError:
                time.sleep(3)


def find_asset(name, assets=None):
    """The file `name` from the --assets folders (one or a list), else from the repository's own helpers; None if nowhere."""
    folders = [assets] if isinstance(assets, (str, Path)) else list(assets or [])
    for folder in [Path(f) for f in folders] + list(REPO_ASSETS):
        if "/" not in name and "\\" not in name and (folder / name).is_file():
            return folder / name
    return None


def _step(step, machine, assets=None):
    """Runs one step; returns (ok, why)."""
    if "run" in step:
        rc, out = machine.run(step["run"], step.get("timeout", 120))
        want = step.get("rc", 0)
        if rc != want:
            return False, f"exit {rc}, wanted {want}: {out.strip()[-300:]}"
        if "output" in step and step["output"] not in out:
            return False, f"the output lacks {step['output']!r}: {out.strip()[-300:]}"
        return True, ""
    if "wait" in step:
        end = time.monotonic() + step.get("timeout", 120)
        while True:
            rc, out = machine.run(step["wait"], 60)
            if rc == 0:
                return True, ""
            if time.monotonic() >= end:
                return False, f"timed out; the last answer: exit {rc}: {out.strip()[-200:]}"
            time.sleep(step.get("every", 5))
    if "put" in step:
        if "asset" in step:
            source = find_asset(step["asset"], assets)
            if source is None:
                return False, f"no asset {step['asset']} in the assets folders (run --assets FOLDER) or the repository"
            machine.put(step["put"], source.read_bytes())
        else:
            machine.put(step["put"], step.get("text", "").encode())
        return True, ""
    if "power_cycle" in step:
        kwargs = {}
        if not step.get("login", True):
            kwargs.update(login=False, settle=step.get("settle", 90))
        if step.get("offline", False):
            kwargs["network"] = False
        machine.power_cycle(**kwargs)
        return True, ""
    if "network" in step:
        machine.network(step["network"] == "on")
        return True, ""
    if "guest_restart" in step:
        if machine.guest_restart(step.get("timeout", 900)):
            return True, ""
        return False, "the guest did not restart by itself in time"
    if "graphical_login" in step:
        machine.graphical_login()
        return True, ""
    return False, "unknown step"


def run(scenario, machine, assets=None):
    """Runs a scenario's steps in order on `machine` until one fails; the result as a dict."""
    started = time.monotonic()
    steps = []
    ok = True
    for step in scenario.steps:
        t = time.monotonic()
        try:
            good, why = _step(step, machine, assets)
        except Exception as e:  # noqa: BLE001 - a broken machine is a failed step, said in the report
            good, why = False, f"the step broke: {e!r}"
        steps.append({"step": describe(step), "ok": good, "why": why, "seconds": round(time.monotonic() - t, 1)})
        if not good:
            ok = False
            break
    result = "pass" if ok else "fail"
    return {"name": scenario.name, "description": scenario.description, "expect": scenario.expect, "result": result,
            "as_expected": result == scenario.expect, "seconds": round(time.monotonic() - started), "steps": steps}


def report(results):
    """The Markdown report and whether every scenario ended as expected."""
    ok = all(r["as_expected"] for r in results)
    lines = ["# Fault-injection results", "", f"Verdict: {'PASS' if ok else 'FAIL'} ({len(results)} scenarios)", "",
             "| Scenario | Expected | Result | As expected | Seconds |", "|---|---|---|---|---|"]
    for r in results:
        lines.append(f"| {r['name']} | {r['expect']} | {r['result']} | {'yes' if r['as_expected'] else 'NO'} | {r['seconds']} |")
    for r in results:
        failed = [s for s in r["steps"] if not s["ok"]]
        if failed:
            lines += ["", f"## {r['name']}", "", r["description"], "", f"Failed at: {failed[0]['step']}", "",
                      f"Why: {failed[0]['why']}"]
    return "\n".join(lines) + "\n", ok


class VmMachine:
    """An installed disk on a fresh overlay, driven over its serial console (the harness of tools/vm)."""

    def __init__(self, install, work, rpms=None, mem=6144, smbios=None):
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import firstboot_check
        import livevm
        import tools_check
        import vmserver
        self._fb, self._livevm, self._tc = firstboot_check, livevm, tools_check
        self.install, self.work, self.mem, self.smbios = Path(install), Path(work), mem, smbios
        self.work.mkdir(parents=True, exist_ok=True)
        self.user, self.password = (self.install / "harness-login.txt").read_text().split()
        self.overlay = vmserver.make_overlay(self.install / "target.qcow2", self.work / "overlay.qcow2")
        (self.work / "OVMF_VARS.fd").write_bytes((self.install / "install" / "OVMF_VARS.fd").read_bytes())
        self.vm = self._start()
        self._login()
        if rpms:
            self._fb.install_rpms(self.vm, rpms)
        # past the first-boot setup, as every scenario starts from a set-up machine
        self.vm.run("S touch /etc/nisse-setup-done; sync", 60)
        self.power_cycle()

    def _login(self):
        self._fb.login(self.vm, self.user, self.password)
        self.vm.run(QUIET_SHELL, 30)
        self._logged_in = True

    def _start(self):
        extra = ("-smbios", self.smbios) if self.smbios else ()
        return self._livevm.Vm(None, self.work, mem=self.mem, disks=[self.overlay], fresh_vars=False, extra_args=extra)

    def run(self, command, timeout):
        out, rc = self.vm.run(command, timeout)
        return rc, clean(out, command)

    def put(self, path, data):
        self.vm.put(path, data)

    def network(self, on):
        # the virtual cable of the guest's one network card (livevm: -netdev user,id=n0)
        self.vm.monitor(f"set_link n0 {'on' if on else 'off'}")

    def power_cycle(self, login=True, settle=90, network=True):
        if self._logged_in:
            try:
                self.vm.run("S sync", 60)
            except Exception:  # noqa: BLE001 - a hung guest is what a power cycle is for
                pass
        self.vm.close()
        time.sleep(3)
        self.vm = self._start()
        if not network:
            # pulled before the boot gets far (GRUB and the kernel take seconds): the boot has no network (N-806)
            self.network(False)
        if login:
            self._login()
        else:
            # a boot meant to fail (N-803): give it its time, and no console login
            self._logged_in = False
            time.sleep(settle)

    def guest_restart(self, timeout):
        try:
            self.vm.expect("Restarting system", timeout)
        except Exception:  # noqa: BLE001
            return False
        self.vm.close()
        time.sleep(3)
        self.vm = self._start()
        self._login()
        return True

    def graphical_login(self):
        time.sleep(20)
        self._tc.log_in_graphically(self.vm, self.password)
        self.vm.prepare_session()

    def close(self):
        self.vm.close()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    sub = ap.add_subparsers(dest="command", required=True)
    check = sub.add_parser("check")
    check.add_argument("scenarios", nargs="+")
    go = sub.add_parser("run")
    go.add_argument("--install-dir", required=True)
    go.add_argument("--work", required=True)
    go.add_argument("--rpms")
    go.add_argument("--assets", action="append", default=[],
                    help="a folder of files the scenarios put into the guest by name (put with asset); more than one may be given")
    go.add_argument("scenarios", nargs="+")
    args = ap.parse_args(argv)
    try:
        scenarios = [load(p) for p in args.scenarios]
    except ScenarioError as e:
        print(f"faults: {e}")
        return 2
    if args.command == "check":
        for s in scenarios:
            print(f"ok   {s.name}: {len(s.steps)} step{'' if len(s.steps) == 1 else 's'}, expect {s.expect}")
        return 0
    work = Path(args.work)
    results = []
    for s in scenarios:
        print(f"running {s.name}", flush=True)
        machine = None
        try:
            machine = VmMachine(args.install_dir, work / s.name, args.rpms, smbios=s.smbios)
            results.append(run(s, machine, args.assets))
        except Exception as e:  # noqa: BLE001 - a machine that never came up fails the scenario, in the report
            results.append({"name": s.name, "description": s.description, "expect": s.expect, "result": "fail",
                            "as_expected": False, "seconds": 0,
                            "steps": [{"step": "start the machine", "ok": False, "why": repr(e), "seconds": 0}]})
        finally:
            if machine:
                machine.close()
            # the overlay is a throwaway several GB big: gone once the scenario is (they once filled C:)
            remove_overlays(work / s.name)
        print(f"     {results[-1]['result']} ({'as expected' if results[-1]['as_expected'] else 'NOT as expected'})", flush=True)
        # the report so far, so a long run never hides a failure until its end
        (work / "report.json").write_text(json.dumps(results, indent=1))
    md, ok = report(results)
    (work / "report.md").write_text(md)
    (work / "report.json").write_text(json.dumps(results, indent=1))
    print(md)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
