#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Microsoft Office installed with a double-click in a throwaway machine, and Outlook used with a local mailbox (N-927k, N-927l).

    python tools/vm/install_disk.py ISO --out DIR --wizard          (once: install, and leave the first boot unused)
    python tools/vm/office_check.py --install-dir DIR --work W --rpms FOLDER [--from open] [--minutes 10]

FOLDER holds the packages under test (nisse-wine-engine, nisse-winrun and what they need). The installer comes from Microsoft, and running it accepts Microsoft's terms for a test nobody signs in to.
--from open goes on with the machine W has from the run before, where Office is installed. The pictures in W are to be looked at: the judge does not see an empty window.
"""
import argparse
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import screen_check  # noqa: E402
import vmserver  # noqa: E402

SETUP = "https://c2rsetup.officeapps.live.com/c2r/download.aspx?ProductreleaseID=O365ProPlusRetail&platform=x64&language=en-us&version=O16GA"
WIDTH, HEIGHT = 1920, 1080
MIN_KEYS = 10000
STORE = "/home/$NAME/.local/share/nisse/windows"
FOLDER = f"ls -d {STORE}/prefixes/officesetup* 2>/dev/null | head -1"
OUTLOOK = r"C:\Program Files\Microsoft Office\root\Office16\OUTLOOK.EXE"
SUBJECT = "nisse check"
NAMED = {" ": "spc", ".": "dot", ",": "comma", "-": "minus", "/": "slash", "\n": "ret", "\t": "tab"}
# asks Outlook itself what is in Drafts (16)
DRAFTS = 'Set o = CreateObject("Outlook.Application")\r\nFor Each m In o.GetNamespace("MAPI").GetDefaultFolder(16).Items\r\nWScript.Echo "DRAFT " & m.Subject\r\nNext\r\n'


def keys(text):
    """The names QEMU has for the keys that type TEXT on an American keyboard."""
    return [NAMED.get(c) or (f"shift-{c.lower()}" if c.isupper() else c) for c in text]


def install_error(log):
    """The error Office's installer ended with; its own codes have five digits, the rest are detours."""
    found = re.findall(r'"ErrorCode": (30\d{3}), "ErrorType": "([^"]*)"', log)
    return " ".join(found[-1]) if found else ""


def over(error, ended, still):
    """Whether the installer has given up. It retries a failed download by itself, so an error counts when nothing has arrived for four minutes (STILL looks of 30 seconds)."""
    return ended or (bool(error) and still >= 8)


def judge(facts):
    """What is wrong, one line each; empty when Outlook works."""
    if not facts.get("installed"):
        return ["the installer did not finish: " + (facts.get("install_said") or "it said nothing")]
    problems = []
    if facts.get("engine") != "nisse-wine":
        problems.append(f"it ran with {facts.get('engine')} and not with nisse's own Wine")
    if facts.get("registry_keys", 0) < MIN_KEYS:
        problems.append(f"Office's registry holds {facts.get('registry_keys', 0)} keys, not the {MIN_KEYS} and more it needs")
    if not facts.get("menu"):
        problems.append("Outlook is not in the menu")
    elif "nisse-win-run --in" not in facts.get("menu_exec", ""):
        problems.append("the menu entry does not start through nisse: " + facts.get("menu_exec", ""))
    if facts.get("unhandled"):
        problems.append("it crashed: " + facts["unhandled"])
    if facts.get("minutes_open", 0) < facts.get("minutes_wanted", 10):
        problems.append(f"Outlook was gone after {facts.get('minutes_open', 0):.1f} minutes")
    if not any(re.search(r"\bOutlook\b", w) for w in facts.get("windows", [])):
        problems.append("no Outlook window: " + ", ".join(facts.get("windows", [])))
    if not facts.get("draft_after_restart"):
        problems.append("the message was not in Drafts after a restart")
    return problems


class Run:
    def __init__(self, guest, work, facts):
        self.g, self.work, self.facts = guest, work, facts
        self.began = time.time()

    def shot(self, name):
        self.g.vm.shot(f"{time.strftime('%H%M%S')}-{name}.png")

    def say(self, text):
        print(f"{(time.time() - self.began) / 60:5.1f} min  {text}", flush=True)

    def type(self, text):
        for k in keys(text):
            self.g.vm.monitor(f"sendkey {k}")
            time.sleep(0.15)

    def start(self, command):
        """COMMAND from the person's session, on its own."""
        self.g.vm.put("/tmp/office-start.sh", (command + "\n").encode())
        self.g.run("chmod 644 /tmp/office-start.sh; U systemd-run --user --collect bash /tmp/office-start.sh")

    def packages(self, rpms):
        server = firstboot_check.serve_folder(rpms)
        try:
            url = f"http://10.0.2.2:{server.server_address[1]}"
            names = " ".join(f"'{r.name}'" for r in sorted(Path(rpms).glob("*.rpm")))
            said = self.g.marked(f"mkdir -p /tmp/rpms && cd /tmp/rpms && for f in {names}; do curl -sSfO \"{url}/$f\" || break; done; dnf -y --nogpgcheck install {names} 2>&1 | tail -4; rpm -q nisse-wine-engine nisse-winrun", 1500)
        finally:
            server.shutdown()
        self.say(said)
        if "not installed" in said:
            raise RuntimeError("the packages under test did not install")

    def install(self, minutes=80):
        self.g.run(f"U sh -c 'mkdir -p ~/Downloads && curl -sSL -o ~/Downloads/OfficeSetup.exe \"{SETUP}\"'", 300)
        self.start('kioclient exec "$HOME/Downloads/OfficeSetup.exe"')
        end, size, still = time.time() + minutes * 60, -1, 0
        while time.time() < end:
            time.sleep(30)
            said = self.g.marked(f"d=$({FOLDER}); du -sm \"$d/drive_c/Program Files/Microsoft Office\" 2>/dev/null | cut -f1; ls \"$d/drive_c/Program Files/Microsoft Office/root/Office16/OUTLOOK.EXE\" 2>/dev/null | wc -l;"
                                 " pgrep -x nisse-win-run >/dev/null && echo running || echo ended; cat ~$NAME/.local/state/nisse/windows/windows.status 2>/dev/null").split("\n") + [""] * 4
            now = int(said[0]) if said[0].isdigit() else 0
            still = still + 1 if now == size else 0
            size = now
            if still in (0, 4):
                self.say(f"{size} MB, {' '.join(said[-6:]).strip()}")
                self.shot("install")
            error = install_error(self.log_of_office())
            if over(error, "ended" in said, still):
                self.facts["install_said"] = "" if "ended" in said and "1" in said[1:3] else error or "it ended"
                break
            if "1" in said[1:3] and still >= 10:      # everything is there and nothing has come for five minutes: its last page waits for a click
                break
        self.shot("installed")
        self.look()
        self.facts["installed"] = not self.facts.get("install_said") and self.facts["outlook_there"]

    def log_of_office(self):
        return self.g.marked(f"d=$({FOLDER}); for f in $(ls -t \"$d\"/drive_c/users/$NAME/AppData/Local/Temp/*-20*.log 2>/dev/null | head -4); do tr -d '\\000' < $f | grep -a -o -E '\"ErrorCode\": 30[0-9]{{3}}, \"ErrorType\": \"[^\"]*\"'; done | tail -3")

    def look(self):
        """What the installer left, whichever run it was."""
        # the registry is written to its file only now and then: ask the engine that has it open
        said = self.g.marked(f"d=$({FOLDER}); ls \"$d/drive_c/Program Files/Microsoft Office/root/Office16/OUTLOOK.EXE\" >/dev/null 2>&1 && echo there || echo missing;"
                             " U env WINEPREFIX=\"$d\" WINEDEBUG=-all /opt/nisse/wine/bin/wine reg query 'HKLM\\Software\\Microsoft\\Office\\ClickToRun\\REGISTRY' /s 2>/dev/null | grep -c '^HKEY';"
                             " basename \"$d\"; python3 -c 'import json,glob; r=json.load(open(glob.glob(\"" + STORE.replace("$NAME", "'$NAME'") + "/records/officesetup*.json\")[0])); print(next((k for k,v in r[\"engine_dirs\"].items() if \"@\" not in v), \"?\"))';"
                             " f=$(find /home/$NAME/.local/share/applications -name 'Outlook*.desktop' | head -1); echo \"$f\"; grep -m1 ^Exec= \"$f\"", 300).split("\n") + [""] * 6
        self.facts.update(outlook_there=said[0] == "there", registry_keys=int(said[1]) if said[1].isdigit() else 0, folder=said[2], engine=said[3], menu=said[4], menu_exec=said[5].removeprefix("Exec="))

    def windows(self):
        return [w for w in self.g.marked("p=$(pgrep -u $NAME -x plasmashell | head -1); eval $(tr '\\0' '\\n' < /proc/$p/environ | grep -E '^(DISPLAY|XAUTHORITY)=');"
                                         " command -v xwininfo >/dev/null || dnf -y -q install xwininfo >/dev/null 2>&1;"
                                         " U env DISPLAY=$DISPLAY XAUTHORITY=$XAUTHORITY xwininfo -root -tree 2>/dev/null | sed -n 's/^ *0x[0-9a-f]* \"\\(.*\\)\": (\"[a-z].*/\\1/p' | sort -u", 200).split("\n") if w]

    def outlook(self, args, log):
        self.start(f"nisse-win-run --in '{self.facts['folder']}' -- '{OUTLOOK}' {args}")
        self.say("Outlook " + args)
        self.log = f"~$NAME/.local/state/nisse/windows/logs/{self.facts['folder']}.menu.log"

    def alive(self):
        return self.g.marked("pgrep -f 'OUTLOOK.EXE' >/dev/null && echo yes") == "yes"

    def crash(self):
        return self.g.marked(f"grep -m1 -a -E 'Unhandled|unimplemented function' {self.log}")[:200]

    def close(self):
        for combination in ("alt-f4",):
            self.g.vm.monitor("sendkey " + combination)
            time.sleep(20)
        self.g.run("U env WINEPREFIX=$(" + FOLDER + ") /opt/nisse/wine/bin/wineserver -k; sleep 5")

    def use(self, minutes):
        self.facts["minutes_wanted"] = minutes
        self.outlook("/PIM check", "open")
        began = time.time()
        while time.time() - began < minutes * 60:
            time.sleep(30)
            self.shot("open")
            self.facts["unhandled"] = self.crash()
            if self.facts["unhandled"] or not self.alive():
                break
            if 90 < time.time() - began < 125:      # it has settled: write a message with the keyboard, as a person would
                self.g.vm.monitor("sendkey ctrl-shift-m")
                time.sleep(12)
                self.type("\t\t" + SUBJECT + "\tWritten in nisse.")
                self.g.vm.monitor("sendkey ctrl-s")
                time.sleep(4)
                self.shot("message")
                self.g.vm.monitor("sendkey esc")
        self.facts["minutes_open"] = (time.time() - began) / 60 + 0.01
        self.facts["windows"] = self.windows()
        self.say("windows: " + "; ".join(self.facts["windows"]))
        self.close()
        if self.facts["unhandled"]:
            return
        self.outlook("/profile check", "again")
        time.sleep(90)
        self.shot("again")
        self.g.vm.put("/tmp/drafts.vbs", DRAFTS.encode())
        said = self.g.marked(f"d=$({FOLDER}); cp /tmp/drafts.vbs \"$d/drive_c/drafts.vbs\"; chmod 644 \"$d/drive_c/drafts.vbs\"; U env WINEPREFIX=\"$d\" WINEDEBUG=-all timeout 120 /opt/nisse/wine/bin/wine cscript 'C:\\drafts.vbs' 2>/dev/null | tr -d '\\r'", 200)
        self.facts["draft_after_restart"] = f"DRAFT {SUBJECT}" in said
        self.close()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the machine's disk and the pictures")
    ap.add_argument("--rpms", help="the packages under test")
    ap.add_argument("--from", dest="start", choices=("install", "open"), default="install")
    ap.add_argument("--minutes", type=float, default=10)
    ap.add_argument("--mem", type=int, default=8192)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"office_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = work / "overlay.qcow2"
    if args.start == "install":
        overlay = vmserver.make_overlay(install / "target.qcow2", overlay)
        (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    facts = {}

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False, rtc_base="utc", tablet=True,
                         extra_args=("-vga", "none", "-device", f"virtio-vga,xres={WIDTH},yres={HEIGHT}"))

    vm = start()
    try:
        guest = screen_check.Guest(vm, user, password)
        if args.start == "install":
            guest.run("touch /etc/nisse-setup-done; sync")
            vm.close()                      # a guest restart hangs under WHPX (N-307): power-cycle
            time.sleep(3)
            vm = start()
            guest = screen_check.Guest(vm, user, password)
        run = Run(guest, work, facts)
        if args.rpms:
            run.packages(args.rpms)
        time.sleep(20)
        guest.screen("observe")
        guest.screen(f"act click {WIDTH // 2} {HEIGHT // 2}")   # the clock gives way to the password box
        time.sleep(4)
        guest.screen("observe")
        guest.type_password()
        time.sleep(45)
        guest.run("pkill -u $NAME -x nisse-welcome; U systemd-run --user --collect systemd-inhibit --what=idle:sleep --who=test --why=test sleep 12h;"
                  " U kwriteconfig6 --file kscreenlockerrc --group Daemon --key Autolock --type bool false")
        if args.start == "install":
            run.install()
        else:
            run.look()
            facts["installed"] = facts["outlook_there"]
        run.say(str(facts))
        if facts["installed"]:
            run.use(args.minutes)
        guest.run("sync")
    finally:
        vm.close()
    print("facts:", facts)
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print("PASS: Office installed from a double-click, and Outlook was used, closed and opened again")
    return 0


if __name__ == "__main__":
    sys.exit(main())
