# SPDX-License-Identifier: GPL-2.0-or-later
"""N-901n: try a candidate install-only session on a normally booted ISO without repacking: patch the session script in the running live system, point the autologin
at the install session, restart the login manager and look. Usage: python install_session_try.py ISO OUTDIR SESSION_SCRIPT CLIENT_SCRIPT"""
import base64
import random
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402

sys.stdout.reconfigure(encoding="utf-8", errors="replace")


def one(vm, cmd, timeout=60):
    """vm.run with the marker on the same line: sudo flushes typed-ahead input on the serial tty, which loses a separate marker line."""
    tag = f"__D{random.randint(100000, 999999)}__"
    pat = re.compile(tag + r"(\d+)__")
    with vm.lock:
        vm.buf = ""
    vm.send(f"{cmd}; echo {tag}$?__\n")
    end = time.time() + timeout
    while time.time() < end:
        with vm.lock:
            text = livevm.clean(vm.buf)
        m = pat.search(text)
        if m:
            return text[: m.start()], int(m.group(1))
        time.sleep(0.3)
    raise TimeoutError(f"timed out: {cmd[:80]!r}; tail: {livevm.clean(vm.buf)[-300:]!r}")


def put(vm, path, text, mode="0755"):
    vm.put("/tmp/try.file", text.encode())
    one(vm, f"sudo -n install -m {mode} /tmp/try.file {path}", 60)


def main(iso, out, session, client):
    vm = livevm.Vm(iso, out, mem=4096)
    try:
        vm.expect("BdsDxe: starting", 90)
        sock = vm._connect(vm.mon_port)
        time.sleep(3)
        sock.sendall(b"sendkey i\n")  # the install row: the only boot where sudo is not held for a nisse approval
        time.sleep(1)
        sock.close()
        vm.expect("login:", 420)
        vm.send("liveuser\n")
        time.sleep(4)
        vm.run("export HOME=/home/liveuser; cd ~", 30)
        time.sleep(75)  # the stock install session runs and fails; patch after it ended
        one(vm, "sudo -n true", 60)
        put(vm, "/usr/libexec/nisse/nisse-install-session", Path(session).read_text())
        put(vm, "/usr/libexec/nisse/nisse-install-client", Path(client).read_text())
        one(vm, "sudo -n sed -i 's/^Session=.*/Session=nisse-install.desktop/' /etc/plasmalogin.conf; grep '^Session' /etc/plasmalogin.conf", 30)
        one(vm, "sudo -n systemctl restart plasmalogin", 30)
        time.sleep(100)
        vm.shot("session-try.png")
        for c in ["ps -eo pid,etime,cmd | grep -E '[k]win_wayland|[p]lasmashell|[l]iveinst|[s]litherer|[X]wayland' | cut -c1-140",
                  "sudo -n journalctl -b --no-pager -o short | grep -E 'webui|slitherer|ended abruptly|Xwayland' | tail -8 | cut -c1-200"]:
            o, _ = one(vm, c, 60)
            print("### " + c + "\n" + o, flush=True)
    finally:
        vm.close()


if __name__ == "__main__":
    main(*sys.argv[1:5])
