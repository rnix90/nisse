# SPDX-License-Identifier: GPL-2.0-or-later
import json
from pathlib import Path

import pytest

from nisse_hw.detect import Profile
from nisse_hw.route import MAX_ATTEMPTS, Plan, execute, main, plan, secure_boot_enabled

PROFILES = Path(__file__).resolve().parents[1] / "nisse_hw" / "profiles.toml"
UNIT = Path(__file__).resolve().parents[2] / "packaging" / "rpm" / "nisse-hw" / "nisse-hwroute.service"
T2_REPO = "copr:copr.fedorainfracloud.org:sharpenedblade:t2linux"


def argv_strings(p: Plan) -> list[str]:
    return [" ".join(c) for c in p.commands]


def test_surface_adds_the_linux_surface_repo_and_installs_its_kernel():
    cmds = plan(Profile.SURFACE, PROFILES, release="44").commands
    assert cmds[0][0] == "install" and cmds[0][-1] == "/etc/yum.repos.d/linux-surface.repo"
    install = next(c for c in cmds if c[:2] == ("dnf", "install"))
    assert "kernel-surface" in install and "-y" in install
    assert "kernel-surface-default-watchdog" in install, "or the next Fedora kernel would become the default"


def test_the_surface_repo_trusts_the_pinned_key_only():
    repo = (UNIT.parent / "linux-surface.repo").read_text()
    assert "gpgcheck=1" in repo and "gpgkey=file:///usr/share/nisse/hw/surface.asc" in repo
    assert "baseurl=https://" in repo


def test_t2_enables_the_t2linux_copr_and_swaps_in_its_kernel():
    p = plan(Profile.APPLE_T2, PROFILES, release="44")
    assert ("dnf", "copr", "enable", "-y", "sharpenedblade/t2linux") in p.commands
    swap = next(c for c in p.commands if c[:2] == ("dnf", "swap"))
    assert f"--from-repo={T2_REPO}" in swap and swap[-2:] == ("kernel", "kernel")
    assert any("Secure Boot" in n for n in p.notes)


def test_pre_t2_installs_the_broadcom_wifi_driver_and_never_a_kernel():
    p = plan(Profile.APPLE_PRE_T2, PROFILES, release="44")
    text = argv_strings(p)
    assert any("rpmfusion-nonfree-release-44.noarch.rpm" in c for c in text)
    assert "dnf install -y broadcom-wl" in text
    assert not any("kernel" in c for c in text)


# review N-812d: a package given by URL is not signature-checked by default (dnf5: localpkg_gpgcheck = 0), and its scriptlets run as root.
# The RPM Fusion key comes from distribution-gpg-keys, as nisse-extras's own repository does, and the check is asked for outright.
def test_pre_t2_checks_the_rpm_fusion_release_package_signature():
    text = argv_strings(plan(Profile.APPLE_PRE_T2, PROFILES, release="44"))
    key = "rpm --import /usr/share/distribution-gpg-keys/rpmfusion/RPM-GPG-KEY-rpmfusion-nonfree-fedora-44"
    release = next(c for c in text if "rpmfusion-nonfree-release-44" in c)
    assert key in text and text.index(key) < text.index(release)
    assert "--setopt=localpkg_gpgcheck=1" in release


def test_generic_has_no_commands():
    assert plan(Profile.GENERIC, PROFILES, release="44").commands == ()


def test_release_defaults_to_os_release_or_44(monkeypatch):
    p = plan(Profile.APPLE_PRE_T2, PROFILES)
    assert any("rpmfusion-nonfree-release-" in c for c in argv_strings(p))


def test_execute_success_marks_done(tmp_path):
    p = plan(Profile.SURFACE, PROFILES, release="44")
    calls = []
    assert execute(p, lambda argv: calls.append(tuple(argv)) or 0, tmp_path) == 0
    state = json.loads((tmp_path / "hw-profile.json").read_text())
    assert state == {"profile": "surface", "status": "done", "attempts": 1}
    assert (tmp_path / "hwroute.done").exists()
    assert tuple(calls) == p.commands


def test_execute_offline_is_pending_and_retries_later(tmp_path):
    p = plan(Profile.SURFACE, PROFILES, release="44")
    assert execute(p, lambda argv: 1, tmp_path) == 75
    state = json.loads((tmp_path / "hw-profile.json").read_text())
    assert state["status"] == "pending" and state["attempts"] == 1
    assert not (tmp_path / "hwroute.done").exists()
    assert execute(p, lambda argv: 1, tmp_path) == 75
    assert json.loads((tmp_path / "hw-profile.json").read_text())["attempts"] == 2
    assert execute(p, lambda argv: 0, tmp_path) == 0
    assert json.loads((tmp_path / "hw-profile.json").read_text())["status"] == "done"


def test_execute_stops_at_the_first_failing_command(tmp_path):
    p = plan(Profile.SURFACE, PROFILES, release="44")
    calls = []
    execute(p, lambda argv: calls.append(argv) or 1, tmp_path)
    assert len(calls) == 1


def test_execute_generic_is_done_without_running_anything(tmp_path):
    p = plan(Profile.GENERIC, PROFILES, release="44")
    assert execute(p, lambda argv: pytest.fail("runner must not be called"), tmp_path) == 0
    assert json.loads((tmp_path / "hw-profile.json").read_text())["status"] == "done"
    assert (tmp_path / "hwroute.done").exists()


def test_execute_creates_the_state_directory(tmp_path):
    state = tmp_path / "var" / "lib" / "nisse"
    execute(plan(Profile.GENERIC, PROFILES, release="44"), lambda argv: 0, state)
    assert (state / "hw-profile.json").exists()


def test_cli_dry_run_prints_one_command_per_line(tmp_path, capsys):
    dmi = tmp_path / "dmi"
    dmi.mkdir()
    (dmi / "sys_vendor").write_text("Microsoft Corporation\n")
    (dmi / "product_name").write_text("Surface Go\n")
    rc = main(["--dry-run", "--dmi-root", str(dmi), "--pci-root", str(tmp_path / "none"),
               "--profiles", str(PROFILES), "--state-dir", str(tmp_path / "state")])
    out = capsys.readouterr().out.splitlines()
    assert rc == 0
    assert "linux-surface.repo" in out[0] and any("kernel-surface" in line for line in out)
    assert not (tmp_path / "state").exists()


def unit_sections(text: str) -> dict[str, list[str]]:
    sections: dict[str, list[str]] = {}
    current = ""
    for line in text.splitlines():
        if line.startswith("[") and line.endswith("]"):
            current = line[1:-1]
            sections[current] = []
        elif line and current:
            sections[current].append(line)
    return sections


def test_service_unit_skips_live_sessions_and_retries_until_done():
    sections = unit_sections(UNIT.read_text())
    for line in ("ConditionPathExists=!/var/lib/nisse/hwroute.done", "ConditionKernelCommandLine=!rd.live.image",
                 "After=network-online.target", "StartLimitIntervalSec=0"):
        assert line in sections["Unit"], line
    # Type=exec (review N-812d): multi-user.target does not wait for it
    for line in ("Type=exec", "Restart=on-failure", "RestartSec=300", "RestartForceExitStatus=75"):
        assert line in sections["Service"], line
    assert "StartLimitIntervalSec=0" not in sections["Service"], "systemd ignores it in [Service]"


SB_VAR = "SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c"


def efivars(tmp_path: Path, value: bytes | None) -> Path:
    """A fake /sys/firmware/efi/efivars; the variable is 4 attribute bytes followed by the value."""
    d = tmp_path / "efivars"
    d.mkdir()
    if value is not None:
        (d / SB_VAR).write_bytes(b"\x07\x00\x00\x00" + value)
    return d


def test_secure_boot_enabled_reads_the_efi_variable(tmp_path):
    assert secure_boot_enabled(efivars(tmp_path, b"\x01")) is True


def test_secure_boot_disabled_is_false(tmp_path):
    assert secure_boot_enabled(efivars(tmp_path, b"\x00")) is False


def test_no_efi_variable_means_no_secure_boot(tmp_path):
    assert secure_boot_enabled(tmp_path / "no-efi-here") is False
    assert secure_boot_enabled(efivars(tmp_path, None)) is False


def test_an_empty_or_garbage_variable_is_treated_as_off(tmp_path):
    d = efivars(tmp_path, None)
    (d / SB_VAR).write_bytes(b"")
    assert secure_boot_enabled(d) is False


def test_only_the_surface_profile_has_a_key_to_enroll():
    assert plan(Profile.SURFACE, PROFILES, release="44").key.password == "surface"
    for other in (Profile.GENERIC, Profile.APPLE_T2, Profile.APPLE_PRE_T2):
        assert plan(other, PROFILES, release="44").key is None


class Shim:
    """Stands in for mokutil: what is enrolled and what waits for the next restart."""

    def __init__(self, enrolled=False, waiting=False):
        self.enrolled, self.waiting, self.ran = enrolled, waiting, []

    def runner(self, argv):
        self.ran.append(tuple(argv))
        if "--import" in argv:
            self.hash = Path(argv[argv.index("--hash-file") + 1]).read_text()
            self.waiting = True
        return 0

    def probe(self, argv):
        if "--test-key" in argv:
            return f"{argv[-1]} is " + ("already enrolled" if self.enrolled else "not enrolled")
        if "--list-new" in argv:
            return "[key 1]" if self.waiting else ""
        return "pbkdf-or-not-a-hash" if argv[1] == "--generate-hash=surface" else ""

    def kernel(self):
        return [c for c in self.ran if "kernel-surface" in c]


def test_with_secure_boot_on_the_certificate_comes_first_and_the_kernel_waits(tmp_path):
    # as the newest kernel it would become the default boot entry, and without the certificate the machine would not start it
    p, shim = plan(Profile.SURFACE, PROFILES, release="44"), Shim()
    assert execute(p, shim.runner, tmp_path, secure_boot=True, probe=shim.probe) == 75
    assert any("surface-secureboot" in c for c in shim.ran) and not shim.kernel()
    assert shim.hash.strip() == "pbkdf-or-not-a-hash", "the enrollment is guarded with the password the notice names"
    assert ("mokutil", "--timeout", "-1") in shim.ran, "the blue screen waits for the person"
    state = json.loads((tmp_path / "hw-profile.json").read_text())
    assert state["status"] == "waiting-for-secure-boot-key" and state["failures"] == 0
    assert not (tmp_path / "hwroute.done").exists()
    # looked at again five minutes later: still waiting, and not asked twice
    shim.ran.clear()
    assert execute(p, shim.runner, tmp_path, secure_boot=True, probe=shim.probe) == 75
    assert not any("--import" in c for c in shim.ran) and not shim.kernel()


def test_once_the_certificate_is_enrolled_the_kernel_is_installed(tmp_path):
    p, shim = plan(Profile.SURFACE, PROFILES, release="44"), Shim(enrolled=True)
    assert execute(p, shim.runner, tmp_path, secure_boot=True, probe=shim.probe) == 0
    assert len(shim.kernel()) == 1 and not any("--import" in c for c in shim.ran)
    assert json.loads((tmp_path / "hw-profile.json").read_text())["status"] == "done"


def test_a_person_who_let_the_blue_screen_go_by_is_asked_again(tmp_path):
    p, shim = plan(Profile.SURFACE, PROFILES, release="44"), Shim()
    execute(p, shim.runner, tmp_path, secure_boot=True, probe=shim.probe)
    shim.waiting = False  # the restart came and went with nothing enrolled
    shim.ran.clear()
    execute(p, shim.runner, tmp_path, secure_boot=True, probe=shim.probe)
    assert any("--import" in c for c in shim.ran)


def test_failures_of_both_stages_count_toward_giving_up(tmp_path):
    p, shim = plan(Profile.SURFACE, PROFILES, release="44"), Shim()
    results = [execute(p, lambda argv: 1, tmp_path, secure_boot=True, probe=shim.probe) for _ in range(MAX_ATTEMPTS)]
    assert results == [75] * (MAX_ATTEMPTS - 1) + [1]


def test_the_surface_kernel_installs_once_secure_boot_is_off(tmp_path):
    p = plan(Profile.SURFACE, PROFILES, release="44")
    calls = []
    assert execute(p, lambda argv: calls.append(tuple(argv)) or 0, tmp_path, secure_boot=False) == 0
    assert tuple(calls) == p.commands


def test_secure_boot_does_not_block_profiles_that_do_not_need_it_off(tmp_path):
    for profile in (Profile.GENERIC, Profile.APPLE_PRE_T2):
        state = tmp_path / profile.value
        assert execute(plan(profile, PROFILES, release="44"), lambda argv: 0, state, secure_boot=True) == 0


def surface_args(tmp_path: Path) -> list[str]:
    dmi = tmp_path / "dmi"
    dmi.mkdir()
    (dmi / "sys_vendor").write_text("Microsoft Corporation\n")
    (dmi / "product_name").write_text("Surface Go\n")
    return ["--dmi-root", str(dmi), "--pci-root", str(tmp_path / "none"), "--profiles", str(PROFILES),
            "--efivars-root", str(efivars(tmp_path, b"\x01")), "--state-dir", str(tmp_path / "state")]


def test_the_installer_leaves_the_enrollment_to_the_first_login(tmp_path, monkeypatch):
    monkeypatch.setattr("nisse_hw.route.subprocess.run", lambda *a, **k: pytest.fail("the installer must not ask: nobody has explained the blue screen yet"))
    assert main(["--installing", *surface_args(tmp_path)]) == 0
    assert not (tmp_path / "state").exists()


def read_state(tmp_path: Path) -> dict:
    return json.loads((tmp_path / "hw-profile.json").read_text())


def test_execute_records_a_one_line_last_error(tmp_path):
    p = plan(Profile.SURFACE, PROFILES, release="44")
    assert execute(p, lambda argv: 1, tmp_path) == 75
    err = read_state(tmp_path)["last_error"]
    assert "\n" not in err and "status 1" in err and p.commands[0][0] in err


def test_a_runner_that_cannot_start_dnf_is_a_retryable_error(tmp_path):
    def runner(argv):
        raise FileNotFoundError("dnf")

    p = plan(Profile.SURFACE, PROFILES, release="44")
    assert execute(p, runner, tmp_path) == 75
    state = read_state(tmp_path)
    assert state["status"] == "pending" and "dnf" in state["last_error"] and "\n" not in state["last_error"]


def test_execute_gives_up_after_the_attempt_cap(tmp_path):
    p = plan(Profile.SURFACE, PROFILES, release="44")
    results = [execute(p, lambda argv: 1, tmp_path) for _ in range(MAX_ATTEMPTS)]
    assert results == [75] * (MAX_ATTEMPTS - 1) + [1]
    assert read_state(tmp_path)["status"] == "failed"
    assert execute(p, lambda argv: pytest.fail("a failed state must not run commands again"), tmp_path) == 1


def test_a_new_boot_gets_a_fresh_attempt_budget(tmp_path):
    p = plan(Profile.SURFACE, PROFILES, release="44")
    for _ in range(MAX_ATTEMPTS):
        execute(p, lambda argv: 1, tmp_path, boot_id="boot-1")
    assert read_state(tmp_path)["status"] == "failed"
    assert execute(p, lambda argv: 0, tmp_path, boot_id="boot-2") == 0
    assert read_state(tmp_path)["status"] == "done"


def test_waiting_for_secure_boot_never_uses_up_the_budget(tmp_path):
    p, shim = plan(Profile.SURFACE, PROFILES, release="44"), Shim()
    for _ in range(MAX_ATTEMPTS + 3):
        assert execute(p, shim.runner, tmp_path, secure_boot=True, probe=shim.probe) == 75
    assert read_state(tmp_path)["status"] == "waiting-for-secure-boot-key"
    assert execute(p, lambda argv: 0, tmp_path, secure_boot=False) == 0


def test_retry_flag_resets_the_attempt_count(tmp_path):
    p = plan(Profile.SURFACE, PROFILES, release="44")
    for _ in range(MAX_ATTEMPTS):
        execute(p, lambda argv: 1, tmp_path)
    assert main(["--retry", "--state-dir", str(tmp_path)]) == 0
    state = read_state(tmp_path)
    assert state["attempts"] == 0 and state["status"] == "pending"


def test_main_prints_one_line_for_a_broken_profiles_file(tmp_path, capsys):
    bad = tmp_path / "profiles.toml"
    bad.write_text("this is [not toml")
    dmi = tmp_path / "dmi"
    dmi.mkdir()
    (dmi / "sys_vendor").write_text("Microsoft Corporation\n")
    (dmi / "product_name").write_text("Surface Go\n")
    rc = main(["--dmi-root", str(dmi), "--pci-root", str(tmp_path / "none"), "--profiles", str(bad),
               "--efivars-root", str(tmp_path / "no-efi"), "--state-dir", str(tmp_path / "state")])
    err = capsys.readouterr().err
    assert rc == 1
    assert err.count("\n") == 1 and err.startswith("nisse-hwroute: ") and "Traceback" not in err


def test_retry_that_cannot_write_the_state_prints_one_line_not_a_traceback(tmp_path, monkeypatch, capsys):
    from nisse_hw import route

    def denied(state_dir):
        raise PermissionError(13, "Permission denied", str(state_dir))

    monkeypatch.setattr(route, "retry", denied)
    rc = main(["--retry", "--state-dir", str(tmp_path)])
    err = capsys.readouterr().err
    assert rc == 1
    assert err.count("\n") == 1 and err.startswith("nisse-hwroute: ") and "Traceback" not in err


def test_the_giving_up_line_names_the_remedy(tmp_path, capsys):
    p = plan(Profile.SURFACE, PROFILES, release="44")
    for _ in range(MAX_ATTEMPTS):
        execute(p, lambda argv: 1, tmp_path)
    err = capsys.readouterr().err
    assert "giving up" in err and "nisse-hwroute --retry" in err and "reboot" in err


def test_unit_stops_restarting_after_a_final_failure():
    assert "RestartPreventExitStatus=1" in unit_sections(UNIT.read_text())["Service"]
