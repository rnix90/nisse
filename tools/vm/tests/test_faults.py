# SPDX-License-Identifier: GPL-2.0-or-later
"""N-801: the fault-injection framework: the scenario format, running one against a machine (a fake here), and the report."""
import json
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import faults  # noqa: E402


class FakeMachine:
    """Answers commands from a table (the first key the command starts with); records everything."""

    def __init__(self, answers=None):
        self.answers = answers or {}
        self.log = []
        self.files = {}
        self.waits = {}

    def run(self, command, timeout):
        self.log.append(("run", command))
        for key, (rc, out) in self.answers.items():
            if command.startswith(key):
                if isinstance(rc, list):          # a sequence of answers, one per call (for waits)
                    value = rc.pop(0) if len(rc) > 1 else rc[0]
                    return value, out
                return rc, out
        return 0, ""

    def put(self, path, data):
        self.log.append(("put", path))
        self.files[path] = data

    def power_cycle(self, login=True, settle=90, network=True):
        entry = ("power_cycle",) if login else ("power_cycle", "no-login", settle)
        self.log.append(entry if network else entry + ("offline",))

    def network(self, on):
        self.log.append(("network", on))

    def guest_restart(self, timeout):
        self.log.append(("guest_restart",))
        return self.answers.get("@restart", True)

    def graphical_login(self):
        self.log.append(("graphical_login",))


def write(tmp_path, name, text):
    p = tmp_path / name
    p.write_text(text)
    return p


GOOD = '''
name = "file-survives"
description = "A file written survives a power cycle."
[[step]]
run = "echo hello > /var/tmp/x"
[[step]]
power_cycle = true
[[step]]
run = "cat /var/tmp/x"
output = "hello"
'''


def test_a_scenario_is_read_and_checked(tmp_path):
    s = faults.load(write(tmp_path, "a.toml", GOOD))
    assert s.name == "file-survives" and s.expect == "pass" and len(s.steps) == 3
    for bad, words in [
        ('name = "x"\n', "description"),
        ('name = "x"\ndescription = "d."\n', "no steps"),
        ('name = "x"\ndescription = "d."\n[[step]]\nfly = true\n', "fly"),
        ('name = "x"\ndescription = "d."\nexpect = "maybe"\n[[step]]\nrun = "true"\n', "expect"),
        ('name = "Bad Name"\ndescription = "d."\n[[step]]\nrun = "true"\n', "name"),
        ('name = "x"\ndescription = "d."\n[[step]]\nrun = "true"\npower_cycle = true\n', "one kind"),
    ]:
        with pytest.raises(faults.ScenarioError) as e:
            faults.load(write(tmp_path, "b.toml", bad))
        assert words in str(e.value), (bad, str(e.value))


def test_a_passing_scenario_runs_every_step_in_order(tmp_path):
    s = faults.load(write(tmp_path, "a.toml", GOOD))
    m = FakeMachine({"cat /var/tmp/x": (0, "hello\n")})
    result = faults.run(s, m)
    assert result["result"] == "pass", result
    assert [e[0] for e in m.log] == ["run", "power_cycle", "run"]
    assert all(st["ok"] for st in result["steps"])


def test_a_failing_step_stops_the_scenario_and_says_why(tmp_path):
    s = faults.load(write(tmp_path, "a.toml", GOOD))
    m = FakeMachine({"cat /var/tmp/x": (1, "cat: /var/tmp/x: No such file\n")})
    result = faults.run(s, m)
    assert result["result"] == "fail"
    failed = [st for st in result["steps"] if not st["ok"]]
    assert len(failed) == 1 and "exit 1" in failed[0]["why"] and "No such file" in failed[0]["why"]
    assert len(result["steps"]) == 3          # it stopped at the failing step


def test_waits_retry_until_the_command_works_or_time_runs_out(tmp_path):
    text = 'name = "w"\ndescription = "d."\n[[step]]\nwait = "systemctl is-active x"\ntimeout = 30\nevery = 0\n'
    s = faults.load(write(tmp_path, "w.toml", text))
    m = FakeMachine({"systemctl is-active x": ([3, 3, 0], "")})
    assert faults.run(s, m)["result"] == "pass"
    assert sum(1 for e in m.log if e[0] == "run") == 3
    m = FakeMachine({"systemctl is-active x": ([3], "inactive")})
    s.steps[0]["timeout"] = 0
    r = faults.run(s, m)
    assert r["result"] == "fail" and "timed out" in r["steps"][0]["why"]


def test_files_restarts_and_logins_are_steps_too(tmp_path):
    text = '''name = "k"
description = "d."
[[step]]
put = "/tmp/a.sh"
text = "echo hi"
[[step]]
graphical_login = true
[[step]]
guest_restart = true
timeout = 60
'''
    s = faults.load(write(tmp_path, "k.toml", text))
    m = FakeMachine()
    assert faults.run(s, m)["result"] == "pass"
    assert m.files["/tmp/a.sh"] == b"echo hi"
    assert [e[0] for e in m.log] == ["put", "graphical_login", "guest_restart"]
    m = FakeMachine({"@restart": False})
    assert faults.run(s, m)["result"] == "fail"


def test_a_deliberate_failure_is_reported_as_the_failure_it_should_be(tmp_path):
    text = '''name = "deliberate"
description = "Expects a file that is not there."
expect = "fail"
[[step]]
run = "test -e /nonexistent"
'''
    s = faults.load(write(tmp_path, "d.toml", text))
    r = faults.run(s, FakeMachine({"test -e /nonexistent": (1, "")}))
    assert r["result"] == "fail" and r["as_expected"] is True
    r = faults.run(s, FakeMachine({"test -e /nonexistent": (0, "")}))
    assert r["result"] == "pass" and r["as_expected"] is False


def test_the_report_names_every_scenario_and_the_suite_verdict(tmp_path):
    results = [
        {"name": "a", "description": "A.", "expect": "pass", "result": "pass", "as_expected": True, "seconds": 3, "steps": []},
        {"name": "d", "description": "D.", "expect": "fail", "result": "fail", "as_expected": True, "seconds": 2,
         "steps": [{"step": "run test -e /x", "ok": False, "why": "exit 1"}]},
    ]
    md, ok = faults.report(results)
    assert ok is True
    assert "| a | pass | pass |" in md and "| d | fail | fail |" in md and "exit 1" in md
    results[0]["as_expected"] = False
    results[0]["result"] = "fail"
    md, ok = faults.report(results)
    assert ok is False and "FAIL" in md
    json.dumps(results)


def test_the_shipped_scenarios_load():
    names = {faults.load(p).name for p in sorted((Path(faults.__file__).parent / "faults").glob("*.toml"))}
    assert {"boots-with-nisse-running", "file-survives-power-cycle", "deliberate-failure"} <= names


def test_console_noise_is_taken_out_of_a_commands_output():
    raw = "systemctl is-system-running\ndegraded\n[tester@nisse ~]$ echo __D653847__$?__\n"
    assert faults.clean(raw, "systemctl is-system-running") == "degraded"
    assert faults.clean("hello\n", "cat x") == "hello"


def test_output_with_no_final_newline_shares_the_markers_line_and_is_kept():
    # the second VM run: a file without a final newline put its text on the prompt's line, and the whole line was dropped
    raw = "cat /var/tmp/nisse-fault-probe\r\nstill here[tester@nisse ~]$ echo __D714544__$?__\r\n__D714544__0__\r\n"
    assert faults.clean(raw, "cat /var/tmp/nisse-fault-probe") == "still here"


def test_the_machine_turns_off_pagers_so_nothing_reads_the_console():
    # the second VM run: systemctl's pager read the first letters of the next line typed ("ho __D...")
    assert "SYSTEMD_PAGER=cat" in faults.QUIET_SHELL and "PAGER=cat" in faults.QUIET_SHELL


def test_a_file_can_come_from_the_assets_folder(tmp_path):
    # Stage 8: the probe update repositories are a binary file built in the build VM, too big for text in a scenario
    (tmp_path / "assets").mkdir()
    (tmp_path / "assets" / "probe.tgz").write_bytes(b"\x1f\x8b\x00binary")
    text = 'name = "a"\ndescription = "d."\n[[step]]\nput = "/var/tmp/probe.tgz"\nasset = "probe.tgz"\n'
    s = faults.load(write(tmp_path, "a.toml", text))
    m = FakeMachine()
    assert faults.run(s, m, assets=tmp_path / "assets")["result"] == "pass"
    assert m.files["/var/tmp/probe.tgz"] == b"\x1f\x8b\x00binary"
    r = faults.run(s, FakeMachine())
    assert r["result"] == "fail" and "asset" in r["steps"][0]["why"]


def test_a_put_takes_text_or_an_asset_not_both(tmp_path):
    text = 'name = "b"\ndescription = "d."\n[[step]]\nput = "/x"\ntext = "t"\nasset = "a"\n'
    try:
        faults.load(write(tmp_path, "b.toml", text))
    except faults.ScenarioError:
        return
    raise AssertionError("a put with both text and an asset was taken")


def test_a_power_cycle_can_leave_a_boot_that_cannot_log_in_alone(tmp_path):
    # N-803: a boot that is meant to fail is given time and no login; the next power cycle logs in as usual
    text = """name = "c"
description = "d."
[[step]]
power_cycle = true
login = false
settle = 75
[[step]]
power_cycle = true
"""
    s = faults.load(write(tmp_path, "c.toml", text))
    m = FakeMachine()
    assert faults.run(s, m)["result"] == "pass"
    assert m.log == [("power_cycle", "no-login", 75), ("power_cycle",)]


def test_the_network_cable_can_be_pulled_and_put_back(tmp_path):
    # N-806: no network, at a boot or in a running session, and then the network back
    text = """name = "n"
description = "d."
[[step]]
power_cycle = true
offline = true
[[step]]
network = "on"
[[step]]
network = "off"
"""
    s = faults.load(write(tmp_path, "n.toml", text))
    m = FakeMachine()
    assert faults.run(s, m)["result"] == "pass"
    assert m.log == [("power_cycle", "offline"), ("network", True), ("network", False)]
    bad = 'name = "b"\ndescription = "d."\n[[step]]\nnetwork = "maybe"\n'
    with pytest.raises(faults.ScenarioError):
        faults.load(write(tmp_path, "b.toml", bad))


def test_the_repositorys_own_helpers_are_assets_without_a_folder(tmp_path):
    # the stand-in model and the scenario drivers live in the repository
    text = 'name = "h"\ndescription = "d."\n[[step]]\nput = "/tmp/fault/stub_model.py"\nasset = "stub_model.py"\n'
    s = faults.load(write(tmp_path, "h.toml", text))
    m = FakeMachine()
    assert faults.run(s, m)["result"] == "pass"
    assert b"Messages API" in m.files["/tmp/fault/stub_model.py"]


def test_a_scenario_can_give_the_machine_a_hardware_identity(tmp_path):
    # N-807: spoofed SMBIOS data, as tests/e2e/test_hw_in_vm.sh gives the live ISO
    text = """name = "s"
description = "d."
smbios = "type=1,manufacturer=Microsoft Corporation,product=Surface Go,family=Surface"
[[step]]
run = "true"
"""
    s = faults.load(write(tmp_path, "s.toml", text))
    assert s.smbios == "type=1,manufacturer=Microsoft Corporation,product=Surface Go,family=Surface"
    assert faults.load(write(tmp_path, "t.toml", text.replace('smbios = "type=1,manufacturer=Microsoft Corporation,product=Surface Go,family=Surface"\n', ""))).smbios is None


def test_a_locked_overlay_does_not_stop_the_run(tmp_path, monkeypatch):
    # QEMU on Windows may still hold the overlay for a moment after the machine closes: the cleanup retries and then lets go
    (tmp_path / "overlay.qcow2").write_bytes(b"x")
    calls = {"n": 0}
    real = Path.unlink

    def flaky(self, missing_ok=False):
        calls["n"] += 1
        if calls["n"] < 3:
            raise PermissionError("in use")
        return real(self, missing_ok=missing_ok)

    monkeypatch.setattr(Path, "unlink", flaky)
    monkeypatch.setattr(faults.time, "sleep", lambda s: None)
    faults.remove_overlays(tmp_path)
    assert not (tmp_path / "overlay.qcow2").exists()
    monkeypatch.setattr(Path, "unlink", lambda self, missing_ok=False: (_ for _ in ()).throw(PermissionError("always")))
    faults.remove_overlays(tmp_path)   # never raises
