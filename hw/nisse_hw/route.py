# SPDX-License-Identifier: GPL-2.0-or-later
"""Turn a hardware profile into dnf commands and run them, remembering progress."""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
import tomllib
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Sequence

from nisse_hw.detect import DMI_ROOT, PCI_ROOT, Profile, detect, read_dmi, read_pci_ids

STATE_DIR = Path("/var/lib/nisse")
INSTALLED_PROFILES = Path("/usr/share/nisse/hw/profiles.toml")
EFIVARS = Path("/sys/firmware/efi/efivars")
SECURE_BOOT_VAR = "SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c"
EX_TEMPFAIL = 75
# Failed command runs allowed per boot before the state becomes "failed". At the unit's 5 minute restart interval this
# is about an hour of retrying; a new boot (or `nisse-hwroute --retry`) starts a fresh budget.
MAX_ATTEMPTS = 12
WAITING_FOR_KEY = "waiting-for-secure-boot-key"
BOOT_ID_FILE = Path("/proc/sys/kernel/random/boot_id")


@dataclass(frozen=True)
class SecureBootKey:
    certificate: str
    password: str
    commands: tuple[tuple[str, ...], ...]


@dataclass(frozen=True)
class Plan:
    profile: Profile
    commands: tuple[tuple[str, ...], ...]
    notes: tuple[str, ...]
    # For a kernel signed with a key of its own: how the person's one-time enrollment is asked for (None: any kernel here starts with Secure Boot on).
    key: SecureBootKey | None = None


def _default_release() -> str:
    try:
        for line in Path("/etc/os-release").read_text().splitlines():
            if line.startswith("VERSION_ID="):
                return line.split("=", 1)[1].strip().strip('"')
    except OSError:
        pass
    return "44"


def secure_boot_enabled(efivars: Path = EFIVARS) -> bool:
    """True if UEFI Secure Boot is on. No EFI, or an unreadable variable, counts as off."""
    try:
        data = (efivars / SECURE_BOOT_VAR).read_bytes()
    except OSError:
        return False
    return len(data) > 4 and data[-1] == 1


def plan(profile: Profile, profiles_toml: Path, release: str | None = None) -> Plan:
    """Commands for `profile` from the TOML file, with {release} filled in."""
    release = release or _default_release()
    entry = tomllib.loads(Path(profiles_toml).read_text()).get(profile.value, {})
    fill = lambda commands: tuple(tuple(arg.format(release=release) for arg in cmd) for cmd in commands)
    key = entry.get("secure_boot_key")
    return Plan(profile, fill(entry.get("commands", [])), tuple(entry.get("notes", [])),
                SecureBootKey(key["certificate"], key["password"], fill(key["commands"])) if key else None)


def _one_line(text: object) -> str:
    return " ".join(str(text).split())


def _giving_up(failures: int, last_error: str) -> str:
    return (f"nisse-hwroute: giving up after {failures} failed attempts: {last_error} "
            "(reboot, or run: nisse-hwroute --retry && systemctl start nisse-hwroute)")


def _boot_id() -> str | None:
    try:
        return BOOT_ID_FILE.read_text().strip() or None
    except OSError:
        return None


def _write_state(state_dir: Path, profile: Profile, status: str, attempts: int, failures: int = 0,
                 last_error: str = "", boot_id: str | None = None) -> None:
    state: dict = {"profile": profile.value, "status": status, "attempts": attempts}
    if status != "done":
        state["failures"] = failures
        if boot_id:
            state["boot_id"] = boot_id
        if last_error:
            state["last_error"] = last_error
    (state_dir / "hw-profile.json").write_text(json.dumps(state))


def _read_state(state_dir: Path) -> dict:
    try:
        state = json.loads((state_dir / "hw-profile.json").read_text())
    except (OSError, ValueError):
        return {}
    return state if isinstance(state, dict) else {}


def ask_for_enrollment(key: SecureBootKey, runner: Callable[[Sequence[str]], int], probe: Callable[[Sequence[str]], str]) -> bool:
    """True when the certificate is enrolled. Otherwise makes sure shim will ask the person at the next restart, and waits for them there: the blue screen
    goes away after ten seconds by default, and a person who looked away would have to start over."""
    if "already enrolled" in probe(["mokutil", "--test-key", key.certificate]):
        return True
    if not probe(["mokutil", "--list-new"]).strip():
        hashed = probe(["mokutil", f"--generate-hash={key.password}"]).strip()
        with tempfile.NamedTemporaryFile("w", prefix="nisse-mok-", delete_on_close=False) as f:
            f.write(hashed + "\n")
            f.close()
            runner(["mokutil", "--hash-file", f.name, "--import", key.certificate])
    runner(["mokutil", "--timeout", "-1"])
    return False


def execute(p: Plan, runner: Callable[[Sequence[str]], int], state_dir: Path, secure_boot: bool = False,
            boot_id: str | None = None, probe: Callable[[Sequence[str]], str] | None = None) -> int:
    """Run the plan. Returns 0 when done, 75 (EX_TEMPFAIL) when a command failed and should be retried, and 1 once
    MAX_ATTEMPTS commands have failed in this boot (status "failed", no more retries until the next boot or --retry)."""
    boot_id = boot_id or _boot_id()
    state_dir.mkdir(parents=True, exist_ok=True)
    old = _read_state(state_dir)
    same_boot = old.get("boot_id") == boot_id
    failures = old.get("failures", 0) if same_boot else 0
    if same_boot and old.get("status") == "failed":
        print(_giving_up(failures, old.get("last_error", "unknown error")), file=sys.stderr)
        return 1
    attempts = old.get("attempts", 0) + 1

    def run_all(commands: Sequence[Sequence[str]]) -> int | None:
        """None when every command worked; otherwise what to return, with the failure written down."""
        for cmd in commands:
            try:
                rc = runner(cmd)
                error = "" if rc == 0 else f"{' '.join(cmd)} exited with status {rc}"
            except OSError as e:
                error = f"cannot run {cmd[0]}: {_one_line(e)}"
            if not error:
                continue
            error = _one_line(error)
            total = failures + 1
            if total >= MAX_ATTEMPTS:
                _write_state(state_dir, p.profile, "failed", attempts, total, error, boot_id)
                print(_giving_up(total, error), file=sys.stderr)
                return 1
            _write_state(state_dir, p.profile, "pending", attempts, total, error, boot_id)
            return EX_TEMPFAIL
        return None

    if p.key and secure_boot:
        # the certificate first; the kernel only when the person has enrolled it
        rc = run_all(p.key.commands)
        if rc is not None:
            return rc
        if not ask_for_enrollment(p.key, runner, probe or _output):
            _write_state(state_dir, p.profile, WAITING_FOR_KEY, attempts, failures, boot_id=boot_id)
            return EX_TEMPFAIL
    rc = run_all(p.commands)
    if rc is not None:
        return rc
    _write_state(state_dir, p.profile, "done", attempts)
    (state_dir / "hwroute.done").touch()
    return 0


def _output(cmd: Sequence[str]) -> str:
    try:
        done = subprocess.run(list(cmd), capture_output=True, text=True)
    except OSError:
        return ""
    return done.stdout + done.stderr


def retry(state_dir: Path) -> int:
    """Give a failed (or pending) run a fresh budget: attempts and failures back to zero."""
    old = _read_state(state_dir)
    if old:
        (state_dir / "hw-profile.json").write_text(json.dumps(
            {"profile": old.get("profile", "generic"), "status": "pending", "attempts": 0, "failures": 0}))
    return 0


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="nisse-hwroute", description="Install the kernel and drivers this machine needs.")
    parser.add_argument("--dry-run", action="store_true", help="print the commands, run nothing, change no state")
    parser.add_argument("--state-dir", type=Path, default=STATE_DIR)
    parser.add_argument("--profiles", type=Path, default=None)
    parser.add_argument("--dmi-root", type=Path, default=DMI_ROOT)
    parser.add_argument("--pci-root", type=Path, default=PCI_ROOT)
    parser.add_argument("--efivars-root", type=Path, default=EFIVARS)
    parser.add_argument("--installing", action="store_true", help="in the installer: leave a Secure Boot enrollment to the first login, where it is explained")
    parser.add_argument("--retry", action="store_true", help="forget earlier failed attempts and exit")
    args = parser.parse_args(argv)
    try:
        if args.retry:
            return retry(args.state_dir)
        return _run(args)
    except Exception as e:  # one line for the journal, never a traceback
        print(f"nisse-hwroute: {_one_line(e) or type(e).__name__}", file=sys.stderr)
        return 1


def _run(args: argparse.Namespace) -> int:
    profiles = args.profiles or (INSTALLED_PROFILES if INSTALLED_PROFILES.exists() else Path(__file__).with_name("profiles.toml"))
    profile = detect(read_dmi(args.dmi_root), read_pci_ids(args.pci_root))
    p = plan(profile, profiles)
    secure_boot = secure_boot_enabled(args.efivars_root)
    if args.dry_run:
        print(f"profile: {profile.value}", file=sys.stderr)
        if p.key and secure_boot:
            print("note: Secure Boot is on; the person enrolls a certificate first, and the kernel is installed after that", file=sys.stderr)
        for cmd in p.commands:
            print(" ".join(cmd))
        return 0
    if args.installing and p.key and secure_boot:
        print("nisse-hwroute: Secure Boot is on; the kernel for this machine is set up after the first login")
        return 0
    return execute(p, lambda cmd: subprocess.run(list(cmd)).returncode, args.state_dir, secure_boot)


if __name__ == "__main__":
    sys.exit(main())
