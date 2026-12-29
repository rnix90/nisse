#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Microsoft Office installed with a double-click in a throwaway machine, and Outlook used with a local mailbox (N-927k, N-927l).

    python tools/vm/install_disk.py ISO --out DIR --wizard          (once: install, and leave the first boot unused)
    python tools/vm/office_check.py --install-dir DIR --work W --rpms FOLDER [--from open] [--minutes 10]

FOLDER holds the packages under test (nisse-wine-engine, nisse-winrun and what they need). The installer comes from Microsoft. The test presses Accept under Office's license agreement and sends no
optional data; Bert allowed that for test installations (2026-12-28). Nobody signs in, so Outlook stays without a license and refuses to write a message: that is for the sign-in test.
--from open goes on with the machine W has from the run before, where Office is installed. The pictures in W are to be looked at: the judge does not see an empty window.
"""
import argparse
import contextlib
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
# a folder in the list on the left, whichever it is; Microsoft gives some installations the new look, with a narrow bar beside the list, and this is on the list in both
A_FOLDER = (130, 376)
# the pages Office shows once, and where their button is in the window; "Getting better together" has two, and the right one sends no optional data
FIRST_PAGES = {"Accept the license agreement": (502, 422), "Microsoft respects your privacy": (857, 675), "Getting better together": (798, 675), "Powering your experiences": (857, 675)}


def places(tree):
    """The named windows of `xwininfo -root -tree`: (title, x, y, width, height)."""
    found = re.findall(r'^ *0x[0-9a-f]+ "(.*)": \("[^)]*\)\s+(\d+)x(\d+)[+-]-?\d+[+-]-?\d+\s+\+(-?\d+)\+(-?\d+)', tree, re.M)
    return [(title, int(x), int(y), int(w), int(h)) for title, w, h, x, y in found]


def first_page(windows):
    """The page that waits for a click, and the click: (title, x, y)."""
    for title, x, y, _, _ in windows:
        if title in FIRST_PAGES:
            return title, x + FIRST_PAGES[title][0], y + FIRST_PAGES[title][1]
    return None


def asks(windows):
    """Whether one of Outlook's own questions or errors is on the screen: a small window with the bare name. It has invisible ones of that name too."""
    return any(title == "Microsoft Outlook" and 200 < w < 800 and 80 < h < 400 for title, _, _, w, h in windows)


def install_error(log):
    """The error Office's installer ended with; its own codes have five digits, the rest are detours."""
    found = re.findall(r'"ErrorCode": (30\d{3}), "ErrorType": "([^"]*)"', log)
    return " ".join(found[-1]) if found else ""


def over(error, ended, still, there=False):
    """Whether the installer has given up. It retries a failed download by itself, so an error counts when nothing has arrived for four minutes (STILL looks of 30 seconds).
    Once Outlook is THERE only its quiet last part is left, which gets a quarter of an hour."""
    return ended or (bool(error) and still >= (30 if there else 8))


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
    if not facts.get("folder_opened"):
        problems.append("a click on a folder did not open it")
    if not facts.get("closed"):
        problems.append("Outlook did not end when its window was closed")
    if facts.get("asked_safe_mode"):
        problems.append("it asked for safe mode at the second start")
    if not facts.get("opened_again"):
        problems.append("it did not open a second time")
    return problems


class Run:
    def __init__(self, guest, work, facts):
        self.g, self.work, self.facts = guest, work, facts
        self.began = time.time()

    def shot(self, name):
        """A picture of the screen; gives back its file."""
        return self.g.vm.shot(f"{time.strftime('%H%M%S')}-{name}.png")

    def say(self, text):
        print(f"{(time.time() - self.began) / 60:5.1f} min  {text}", flush=True)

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
                                 " pgrep -x nisse-win-run >/dev/null && echo running || echo ended; cat /home/$NAME/.local/state/nisse/windows/windows.status 2>/dev/null").split("\n") + [""] * 4
            now = int(said[0]) if said[0].isdigit() else 0
            still = still + 1 if now == size else 0
            size = now
            if still in (0, 4):
                self.say(f"{size} MB, {' '.join(said[-6:]).strip()}")
                self.shot("install")
            error = install_error(self.log_of_office())
            if over(error, "ended" in said, still, "1" in said[1:3]):
                self.facts["install_said"] = "" if "ended" in said and "1" in said[1:3] else error or "it ended"
                break
            if "1" in said[1:3] and still >= 24:      # everything is there and nothing has come for twelve minutes: its last page waits for a click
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

    def places(self):
        return places(self.g.marked("p=$(pgrep -u $NAME -x plasmashell | head -1); eval $(tr '\\0' '\\n' < /proc/$p/environ | grep -E '^(DISPLAY|XAUTHORITY)=');"
                                    " command -v xwininfo >/dev/null || dnf -y -q install xwininfo >/dev/null 2>&1;"
                                    " U env DISPLAY=$DISPLAY XAUTHORITY=$XAUTHORITY xwininfo -root -tree 2>/dev/null | grep '\": (\"[a-z]'", 200))

    def windows(self):
        return sorted({w[0] for w in self.places()})

    def click(self, x, y):
        self.g.vm.click(x, y, WIDTH, HEIGHT)

    def outlook(self, args):
        self.start(f"nisse-win-run --in '{self.facts['folder']}' -- '{OUTLOOK}' {args}")
        self.say("Outlook " + args)
        self.log = f"/home/$NAME/.local/state/nisse/windows/logs/{self.facts['folder']}.menu.log"

    def alive(self):
        return self.g.marked("ps -ww -u $NAME -o stat= -o args= | grep -v '^Z' | grep -c '[O]UTLOOK.EXE /'") != "0"

    def crash(self):
        return self.g.marked(f"grep -m1 -a -E 'Unhandled|unimplemented function|stack overflow' {self.log} 2>/dev/null")[:200]

    def close(self):
        """Closes the window as a person does. True when Outlook then ends by itself."""
        self.g.vm.monitor("sendkey alt-f4")
        for _ in range(12):
            time.sleep(5)
            if not self.alive():
                return True
        self.g.run("U env WINEPREFIX=$(" + FOLDER + ") /opt/nisse/wine/bin/wineserver -k; sleep 5")
        return False

    def use(self, minutes, fresh=True):
        self.facts["minutes_wanted"] = minutes
        self.outlook("/PIM check" if fresh else "/profile check")      # /PIM makes the mailbox, and only once
        began = time.time()
        while time.time() - began < minutes * 60:
            time.sleep(20)
            self.shot("open")
            self.facts["unhandled"] = self.crash()
            if self.facts["unhandled"] or (time.time() - began > 60 and not self.alive()):
                break
            there = self.places()
            if asks(there):
                self.say("a small window of Outlook's own is on the screen; see the picture")
            page = first_page(there)
            if page:
                self.say("click: " + page[0])
                self.click(*page[1:])
            elif not self.facts.get("folder_opened") and any(t.startswith("Outlook Today") for t, *_ in there) and time.time() - began > 90:
                self.click(*A_FOLDER)
                time.sleep(8)
                self.facts["folder_opened"] = not any(t.startswith("Outlook Today") for t in self.windows())
        self.facts["minutes_open"] = (time.time() - began) / 60 + 0.01
        self.facts["windows"] = self.windows()
        self.say("windows: " + "; ".join(self.facts["windows"]))
        self.facts["closed"] = self.close()
        if self.facts["unhandled"]:
            return
        self.outlook("/profile check")
        time.sleep(60)
        self.shot("again")
        again = self.places()
        self.facts["asked_safe_mode"] = asks(again)
        self.facts["opened_again"] = any(re.search(r" - Outlook\b", w[0]) for w in again)
        self.close()


@contextlib.contextmanager
def machine(args, facts, kind=Run):
    """The throwaway machine, signed in, with the packages under test in it: the KIND of run to use it with. Turned off at the end."""
    if vmserver.is_network_path(args.work):
        sys.exit(f"the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = work / "overlay.qcow2"
    if args.start == "install":
        overlay = vmserver.make_overlay(install / "target.qcow2", overlay)
        (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False, rtc_base="utc", tablet=True,
                         extra_args=("-vga", "none", "-device", f"virtio-vga,xres={WIDTH},yres={HEIGHT}"))

    vm = start()
    try:
        guest = screen_check.Guest(vm, user, password)
        if args.start == "install":
            # the setup signs itself in at the first boot and takes that back a little later: a machine turned off before then would come up in the setup once more
            guest.run("touch /etc/nisse-setup-done; rm -f /etc/plasmalogin.conf.d/*; sync")
            vm.close()                      # a guest restart hangs under WHPX (N-307): power-cycle
            time.sleep(3)
            vm = start()
            guest = screen_check.Guest(vm, user, password)
        run = kind(guest, work, facts)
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
        yield run
        guest.run("sync")
    finally:
        vm.close()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the machine's disk and the pictures")
    ap.add_argument("--rpms", help="the packages under test")
    ap.add_argument("--from", dest="start", choices=("install", "open"), default="install")
    ap.add_argument("--minutes", type=float, default=10)
    ap.add_argument("--mem", type=int, default=8192)
    args = ap.parse_args(argv)
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")     # Outlook's own titles hold characters a Windows console does not know
    facts = {}
    with machine(args, facts) as run:
        if args.start == "install":
            run.install()
        else:
            run.look()
            facts["installed"] = facts["outlook_there"]
        run.say(str(facts))
        if facts["installed"]:
            run.use(args.minutes, fresh=args.start == "install")
    print("facts:", facts)
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print("PASS: Office installed from a double-click, and Outlook was opened, used, closed and opened again")
    return 0


if __name__ == "__main__":
    sys.exit(main())
