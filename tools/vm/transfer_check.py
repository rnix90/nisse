#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-517b: export a machine and import it on a fresh one, on two throwaway copies of the installed disk.

    python tools/vm/transfer_check.py --install-dir DIR --work W --rpms FOLDER

Machine A gets an app installed after its first-boot baseline, a password in the wallet, Chromium's key in the wallet, an SSH
key and a Chromium login, and exports itself with a passphrase; the file must hold none of those in the clear. Machine B, a
fresh copy: a wrong passphrase imports nothing; the right one (nisse-machine stage, then finish, as setup's helper runs them)
brings the app, the key and the Chromium login over and seals the passwords; the first graphical login fills the wallet
(the person's own nisse-import-wallet service, started through the polkit rule) and the sealed file is gone. The setup page's
own clicks are not driven here (its helper is unit-tested). Exit 0 when all pass.
"""
import argparse
import base64
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import tools_check  # noqa: E402
import vmserver  # noqa: E402

# test values only; none of them is a real secret
WALLET_SECRET = "W4llet-Secret-91"
CHROMIUM_KEY = "Chr0mium-Key-55"
PASSPHRASE = "correct horse battery"
APP = "cowsay"

CHROMIUM_DB = r'''import os, sqlite3
d = os.path.expanduser("~/.config/chromium/Default")
os.makedirs(d, exist_ok=True)
c = sqlite3.connect(os.path.join(d, "Login Data"))
c.execute("CREATE TABLE IF NOT EXISTS logins (origin_url TEXT, username_value TEXT, password_value BLOB, blacklisted_by_user INTEGER)")
c.execute("INSERT INTO logins VALUES ('https://example.org/', 'ana', x'763131deadbeef', 0)")
c.commit()
open(os.path.expanduser("~/.config/chromium/Local State"), "w").write("{}")
'''

CHROMIUM_READ = r'''import os, sqlite3
c = sqlite3.connect(os.path.expanduser("~/.config/chromium/Default/Login Data"))
print(c.execute("SELECT username_value FROM logins WHERE origin_url = 'https://example.org/'").fetchone()[0])
'''


def judge(facts):
    problems = []

    def need(ok, text):
        if not ok:
            problems.append(text)

    need(isinstance(facts.get("baseline"), int) and facts["baseline"] > 100,
         "the first boot did not record the packages the system came with")
    need(facts.get("exported") is True, "the export did not finish")
    need(facts.get("clear_hits") == 0, f"the export file holds a secret in the clear ({facts.get('clear_hits')} found)")
    need(facts.get("wrong_refused") is True, "a wrong passphrase was not refused in words")
    need(facts.get("wrong_left_nothing") is True, "a wrong passphrase still unpacked or installed something")
    need(facts.get("app") is True, f"the app ({APP}) installed after setup was not brought over")
    need(facts.get("ssh_key") is True and facts.get("ssh_private") is True, "the SSH key was not brought over, private to the person")
    need(facts.get("chromium_login") is True, "the Chromium login was not brought over")
    need(facts.get("sealed") is True and facts.get("sealed_clear_hits") == 0,
         "the passwords were not sealed for the first login, or the sealed file holds them in the clear")
    need(facts.get("wallet_password") is True and facts.get("chromium_key") is True,
         "the first login did not put the passwords in the wallet")
    need(facts.get("cred_gone") is True, "the sealed file was still there after the first login")
    return problems


class Machine:
    def __init__(self, install, work, rpms, mem):
        self.install, self.work, self.rpms, self.mem = Path(install), Path(work), rpms, mem
        self.work.mkdir(parents=True, exist_ok=True)
        self.user, self.password = (self.install / "harness-login.txt").read_text().split()
        self.overlay = vmserver.make_overlay(self.install / "target.qcow2", self.work / "overlay.qcow2")
        (self.work / "OVMF_VARS.fd").write_bytes((self.install / "install" / "OVMF_VARS.fd").read_bytes())
        self.vm = self.start()
        firstboot_check.login(self.vm, self.user, self.password)
        firstboot_check.install_rpms(self.vm, self.rpms)
        # the disk was installed from an older image and the RPMs upgraded, which presets no new unit: preset the first-boot
        # list as a fresh install has it, so the power cycle records the packages this system came with
        self.vm.run("S touch /etc/nisse-setup-done; S systemctl preset nisse-baseline.service; sync", 60)
        self.vm.close()
        time.sleep(3)
        self.vm = self.start()
        firstboot_check.login(self.vm, self.user, self.password)
        self.g = tools_check.Guest(self.vm)

    def start(self):
        return livevm.Vm(None, self.work, mem=self.mem, disks=[self.overlay], fresh_vars=False)

    def desktop(self):
        time.sleep(20)
        tools_check.log_in_graphically(self.vm, self.password)
        self.vm.prepare_session()
        self.g = tools_check.Guest(self.vm)

    def close(self):
        self.vm.close()


def machine_a(a, facts):
    g = a.g
    n = g.marked("wc -l < /var/lib/nisse/baseline-packages 2>&1")
    facts["baseline"] = int(n) if n.isdigit() else n
    g.sh(f"S dnf install -y {APP} >/dev/null 2>&1", 900)
    a.desktop()
    g = a.g
    a.vm.put("/var/tmp/wpass", WALLET_SECRET.encode())
    a.vm.put("/var/tmp/ckey", CHROMIUM_KEY.encode())
    a.vm.put("/var/tmp/xpass", PASSPHRASE.encode())
    a.vm.put("/var/tmp/chromium_db.py", CHROMIUM_DB.encode())
    g.sh("secret-tool store --label 'Example Site' service example.org username ana < /var/tmp/wpass; "
         "secret-tool store --label 'Chromium Safe Storage' application chromium < /var/tmp/ckey; "
         "rm -f ~/.ssh/id_ed25519*; mkdir -p ~/.ssh; ssh-keygen -q -t ed25519 -N '' -f ~/.ssh/id_ed25519 -C transfer-check; "
         "python3 /var/tmp/chromium_db.py")
    out = g.marked("nisse-machine export --out /var/tmp/m.nisse < /var/tmp/xpass", 900)
    facts["export_said"] = out[-600:]
    facts["exported"] = '"parts"' in out and g.marked("test -s /var/tmp/m.nisse && echo yes") == "yes"
    key_line = g.marked("sed -n 2p ~/.ssh/id_ed25519")
    hits = 0
    for needle in (WALLET_SECRET, CHROMIUM_KEY, "OPENSSH PRIVATE KEY", key_line[:30] or "unlikely-needle"):
        n = g.marked(f"grep -c -a -F '{needle}' /var/tmp/m.nisse")
        hits += int(n) if n.isdigit() else 1
    facts["clear_hits"] = hits
    encoded = g.marked("base64 -w0 /var/tmp/m.nisse", 300)
    return base64.b64decode(encoded)


def machine_b(b, blob, facts):
    g = b.g
    b.vm.put("/var/tmp/m.nisse", blob)
    b.vm.put("/var/tmp/xpass", PASSPHRASE.encode())
    b.vm.put("/var/tmp/wrongpass", b"not the passphrase")
    # a wrong passphrase: refused in words, nothing unpacked, nothing installed
    wrong = g.marked("S sh -c 'nisse-machine stage --file /var/tmp/m.nisse < /var/tmp/wrongpass'", 300)
    facts["wrong_said"] = wrong[-300:]
    facts["wrong_refused"] = "passphrase is wrong" in wrong
    facts["wrong_left_nothing"] = g.marked(f"S test -e /run/nisse-import && echo there; rpm -q {APP} >/dev/null && echo app") == ""
    # the right one: stage, then finish into the person's account, as setup's helper does
    staged = g.marked("S sh -c 'nisse-machine stage --file /var/tmp/m.nisse < /var/tmp/xpass'", 300)
    finished = g.marked("S nisse-machine finish --user $(id -un)", 1800)
    facts["stage_said"], facts["finish_said"] = staged[-400:], finished[-600:]
    facts["app"] = g.marked(f"rpm -q {APP} >/dev/null && echo yes") == "yes"
    facts["ssh_key"] = g.marked("test -s ~/.ssh/id_ed25519 && echo yes") == "yes"
    facts["ssh_private"] = g.marked("stat -c '%a %U' ~/.ssh/id_ed25519") == f"600 {b.user}"
    b.vm.put("/var/tmp/chromium_read.py", CHROMIUM_READ.encode())
    facts["chromium_login"] = g.marked("python3 /var/tmp/chromium_read.py 2>&1") == "ana"
    cred = "/var/lib/nisse/import/$(id -un).cred"
    facts["sealed"] = g.marked(f"S test -s {cred} && echo yes") == "yes"
    n = g.marked(f"S grep -c -a -F '{WALLET_SECRET}' {cred}")
    facts["sealed_clear_hits"] = int(n) if n.isdigit() else 1
    # the first graphical login: the autostart starts the person's own import service through the polkit rule
    b.desktop()
    g = b.g
    time.sleep(25)
    facts["wallet_password"] = g.marked("secret-tool lookup service example.org username ana") == WALLET_SECRET
    facts["chromium_key"] = g.marked("secret-tool lookup application chromium") == CHROMIUM_KEY
    facts["cred_gone"] = g.marked(f"S test -e {cred} && echo there || echo gone") == "gone"
    facts["import_journal"] = g.marked("journalctl -b -u 'nisse-import-wallet@*' --no-pager | tail -6")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms", required=True)
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"transfer_check: the work folder {args.work} is on a network drive; use a local one")
    work = Path(args.work)
    facts = {}
    try:
        a = Machine(args.install_dir, work / "a", args.rpms, args.mem)
        try:
            blob = machine_a(a, facts)
        finally:
            a.close()
        b = Machine(args.install_dir, work / "b", args.rpms, args.mem)
        try:
            machine_b(b, blob, facts)
        finally:
            b.close()
    finally:
        (work / "facts.json").write_text(json.dumps(facts, indent=1))
    problems = judge(facts)
    for p in problems:
        print("FAIL: " + p)
    if problems:
        return 1
    print("PASS: a machine exported and imported on a fresh one: nothing in the clear, a wrong passphrase imported nothing, "
          "the app, the SSH key and the Chromium login came over, the passwords were sealed and went into the wallet at the "
          "first login, and the sealed file is gone")
    return 0


if __name__ == "__main__":
    sys.exit(main())
