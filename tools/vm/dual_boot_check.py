# SPDX-License-Identifier: GPL-2.0-or-later
"""N-901s: nisse installed beside Windows, on a stand-in Windows disk (tools/vm/windows_disk.sh). Installs into the free space, then starts the disk and checks that every Windows
partition is as it was, that there is still one EFI partition, that the menu has its three rows and that both systems start from it.

Usage: python tools/vm/dual_boot_check.py ISO OUTDIR(no spaces) WINDISK.qcow2 [NISSE_BOOT.rpm]   (the RPM is put on the installed system: for an ISO older than the menu)
"""
import functools
import http.server
import re
import shutil
import sys
import tempfile
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import install_disk  # noqa: E402
import livevm  # noqa: E402
from PIL import Image  # noqa: E402

failed = 0
USER = "tester"


def say(*what):
    print("[dual_boot]", *(str(w).encode("ascii", "backslashreplace").decode() for w in what), flush=True)


def check(name, good, seen=""):
    global failed
    failed += 0 if good else 1
    say("ok  " if good else "FAIL", name, "" if good else seen)


# what must not change: the partitions with their places and ids, and the files (or, under BitLocker, the noise) of Windows itself
LOOK = (r"printf '\n' | sudo -S -p '' sh -c 'sfdisk -d /dev/vda | grep start; blkid /dev/vda1; dd if=/dev/vda3 bs=1M count=64 2>/dev/null | sha256sum;"
        r" dd if=/dev/vda4 bs=1M count=16 2>/dev/null | sha256sum'")


def main(iso, out, windisk, rpm=None):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    disk = out / "target.qcow2"
    shutil.copy(windisk, disk)
    password = install_disk.new_password()
    ks = install_disk.kickstart(USER, password)
    # beside what is there: nothing cleared, nothing initialized, the free space used. The installer's own "use free space" comes to the same.
    ks = ks.replace("zerombr\nclearpart --all --initlabel\n", "ignoredisk --only-use=vda\nclearpart --none\n")
    serve = Path(tempfile.mkdtemp(prefix="dualserve"))
    if rpm:
        shutil.copy(rpm, serve / "nisse-boot.rpm")
        ks = ks.replace("%post\n", "%post\ncurl -sf http://10.0.2.2:8770/nisse-boot.rpm -o /tmp/nb.rpm && rpm -Uvh --force /tmp/nb.rpm; rm -f /tmp/nb.rpm\ngrub2-mkconfig -o /boot/grub2/grub.cfg\n", 1)
    server = http.server.ThreadingHTTPServer(("0.0.0.0", 8770), functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(serve)))
    threading.Thread(target=server.serve_forever, daemon=True).start()

    vm = livevm.Vm(iso, out / "vm", mem=4096, disks=[disk])
    try:
        vm.login()
        vm.put("/tmp/env.sh", b"true\n")
        before = vm.detached(LOOK)
        say("the disk before:\n" + before)
        vm.put("/tmp/ks.cfg", ks.encode())
        vm.run(install_disk.SUDO + " bash -c '" + install_disk.anaconda_command() + "'; sleep 3", 60)
        start, text = time.time(), ""
        while time.time() - start < 3000 and vm.proc.poll() is None:
            time.sleep(30)
            try:
                text = install_disk.asciify(vm.run("tail -c 500 /tmp/anaconda.out", 60)[0])
            except (TimeoutError, OSError):
                continue
            if install_disk.install_failed(text):
                install_disk.collect_logs(vm, out, say)
                raise RuntimeError("the installer failed: " + text)
        say(f"installed after {int(time.time() - start)} s")
    finally:
        vm.close()

    # what the menu starts by itself: Windows, after five seconds
    vm = livevm.Vm(None, out / "vm", mem=4096, disks=[disk], fresh_vars=False)
    try:
        for _ in range(12):  # the firmware takes a moment: until the menu's background is drawn
            time.sleep(1)
            vm.shot("menu.png")
            if Image.open(vm.out / "menu.png").convert("L").getpixel((5, 400)) > 20:
                time.sleep(0.5)
                vm.shot("menu.png")
                break
        try:
            vm.expect("WINDOWS-STAND-IN-STARTED", 90)
            check("left alone, Windows starts", True)
        except TimeoutError:
            vm.shot("not-windows.png")
            check("left alone, Windows starts", False, livevm.clean(vm.buf)[-300:])
    finally:
        vm.close()

    vm = livevm.Vm(None, out / "vm", mem=4096, disks=[disk], fresh_vars=False)
    try:
        for _ in range(12):  # up to the first row, nisse, while the menu is there
            vm.monitor("sendkey up")
        vm.monitor("sendkey ret")
        vm.expect("login:", 600)
        check("nisse starts from its row", True)
        vm.send(f"{USER}\n")
        vm.expect("assword", 60)
        vm.send(f"{password}\n")
        time.sleep(5)
        vm.run("export HOME=$HOME; cd ~", 30)
        vm.put("/tmp/env.sh", b"true\n")
        root = lambda c, t=120: vm.detached(f"echo {password} | sudo -S -p '' sh -c '{c}'", t)
        after = vm.detached(LOOK.replace(r"printf '\n'", f"echo {password}"), 120)
        say("the disk after:\n" + after)
        kept = [l for l in before.splitlines() if l.strip()]
        lost = [l for l in kept if l.lower() not in after.lower()]  # the installer writes the EFI partition's name with other capitals
        check("every Windows partition is where it was and as it was", not lost, lost)
        parts = root("sfdisk -d /dev/vda")
        check("there is still one EFI partition", parts.upper().count("C12A7328-F81F-11D2-BA4B-00A0C93EC93B") == 1, parts)
        check("nisse uses it", "/dev/vda1" in root("findmnt -n -o SOURCE /boot/efi"), root("findmnt /boot/efi"))
        check("Windows Boot Manager's file is there", "bootmgfw.efi" in root("ls /boot/efi/EFI/Microsoft/Boot"), "")
        sums = root("mkdir -p /mnt/w; mount -t ntfs3 -o ro /dev/vda3 /mnt/w && cd /mnt/w && sha256sum -c sums.txt; cd /; umount /mnt/w 2>/dev/null")
        if "OK" in sums or "FAILED" in sums:
            check("the person's files on Windows are whole", "letters.bin: OK" in sums, sums)
        else:
            say("the Windows partition does not open (BitLocker):", sums.strip()[-120:])
        cfg = root("cat /boot/grub2/grub.cfg")
        # nisse's own row comes from its boot entry file; the other two are written in grub.cfg, the last one inside an if (two spaces)
        rows = [r.strip() for r in re.findall(r"^(?:  )?(?:menuentry|submenu) .([^\x27\x22]+)", cfg, re.M)]
        # written always, shown only while an update is on trial (nisse-rollback.cfg is there): not one of the three
        rows = [r for r in rows if r != "Go Back to the Last Good Version"]
        check("no update is on trial", "none" in root("ls /boot/grub2/nisse-rollback.cfg 2>/dev/null || echo none"))
        entry = root("cat /boot/loader/entries/*.conf | grep ^title")
        say("rows:", entry.strip(), rows)
        check("the menu has its three rows", "nisse" in entry and rows == ["Windows", "More Ways to Start"], rows)
        say("free on the EFI partition:", root("df -h --output=size,used,avail /boot/efi | tail -1").strip())
        say("PASS" if not failed else f"{failed} FAILED")
    finally:
        server.shutdown()
        vm.close()


if __name__ == "__main__":
    main(*sys.argv[1:5])
    sys.exit(1 if failed else 0)
