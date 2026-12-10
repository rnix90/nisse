#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-621: can nisse-screen drive a real machine by itself? Setup, login, lock, typing and held keys, judged.

    python tools/vm/install_disk.py ISO --out DIR --wizard           (once: install, and leave the first boot unused)
    python tools/vm/screen_check.py --install-dir DIR --work W       (as often as wanted: the disk is only read, through an overlay)
    ... --rpms FOLDER    first install the RPMs of FOLDER in the guest and start it again, to test a build without a new ISO

Everything on the screen is done by `nisse-screen` inside the guest, asked over the serial console. It clicks the first-boot setup
to the end, logs in by typing the password, locks and unlocks with a password the person saved
and the tools type by name (the value from the person's wallet, N-706), reads back what it typed from a real input box, and kills the
service while Ctrl is held in a drag, after which a plain `a` must arrive as `a`. Last, it starts the AI's tools as the plugin
says, takes a picture, and turns the kill switch on and off again (with a remote login of the person open). A second virtual
mouse then stands in for the person (who must come first), an approval is left waiting (no clicking until it is answered),
and the tray must say when the AI is using the screen. A real SSH login and a forwarded socket are refused while Remote
Screen Control is off and answered once it is on. The click positions are for the 1280x800 screen
of the test machine and for the setup's pages as they are: a changed page makes the check say which step did nothing. W must be
on a local disk. A screenshot of every page is saved there. Exit 0 when everything passes, 1 when not.
"""
import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import controls_check  # noqa: E402
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import vmserver  # noqa: E402

NEXT = "act click 835 644"
SETUP_STEPS = [
    ("welcome", "act click 640 396"),
    ("language", NEXT),
    ("keyboard", NEXT),
    # Import From Another nisse (N-517b): Next with no file is starting fresh
    ("import", NEXT),
    ("theme", NEXT),
    ("hostname", NEXT),
    ("time", NEXT),
    ("choices", NEXT),
    # ESP32 comes ticked and would be downloaded; with nothing ticked the page lets one go on. Its box is at y 241 since its summary
    # went behind a help button (N-518a; it was 304).
    ("boards-untick", "act click 418 241"),
    ("boards", NEXT),
    ("third-party", NEXT),
    ("taskbar", NEXT),
    ("finish", NEXT),
]
# Capitals in a row and shifted signs: what the login screen got wrong without waits around Shift.
TYPED = 'Hello World! ABcdEF (aAbB) 123 ~|\\ "q" `x` $y {Z} <K>'

# The person's desktop uses a layout that moves nearly every key, so exact typing shows the desktop's own keymap is used,
# and has a second one to switch to. The login screen keeps the system's layout.
VARIANT = r"""H=/home/$NAME
U mkdir -p $H/.config
U kwriteconfig6 --file kxkbrc --group Layout --key LayoutList us,de
U kwriteconfig6 --file kxkbrc --group Layout --key VariantList dvorak,
U kwriteconfig6 --file kxkbrc --group Layout --key Use true"""

# Run as root in the guest. U runs a command inside the person's desktop session.
GUEST = r"""export SYSTEMD_PAGER=cat PAGER=cat
SESSION() { loginctl show-seat seat0 -p ActiveSession --value; }
U() { runuser -u "$NAME" -- env XDG_RUNTIME_DIR=/run/user/$(id -u "$NAME") WAYLAND_DISPLAY=wayland-0 \
      DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$(id -u "$NAME")/bus HOME=/home/"$NAME" "$@"; }
box() { rm -f /tmp/box.out; U kdialog --inputbox "screen check" >/tmp/box.out 2>/dev/null & sleep 6; nisse-screen observe >/dev/null; }
"""

# Waits until Ctrl is down on the service's keyboard, then kills the service: the drag is then certainly in progress.
KILL_WHILE_HELD = r"""import struct, subprocess
blocks = open("/proc/bus/input/devices").read().split("\n\n")
node = next(w for b in blocks if 'Name="nisse Screen Keyboard"' in b for w in b.split() if w.startswith("event"))
events = open("/dev/input/" + node, "rb", buffering=0)
drag = subprocess.Popen(["nisse-screen", "act", "drag", "100", "200", "400", "300", "--mod", "ctrl"],
                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
held = False
try:
    while True:
        _, _, kind, code, value = struct.unpack("llHHi", events.read(24))
        if kind == 1 and code == 29 and value == 1:
            subprocess.run(["systemctl", "kill", "-s", "KILL", "nisse-screen"], check=True)
            held = drag.poll() is None or drag.returncode != 0
            break
finally:
    drag.wait(60)
print("HELD" if held else "NOT-HELD")
"""


# Run as the person: starts the AI's tools exactly as the plugin says and asks what the AI would.
MCP_CLIENT = r"""import base64, json, struct, subprocess, sys
config = json.load(open("/usr/share/nisse/claude-plugins/screen/.mcp.json"))
server = next(iter(config["mcpServers"].values()))
tools = subprocess.Popen([server["command"]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)


def ask(number, method, params):
    tools.stdin.write(json.dumps({"jsonrpc": "2.0", "id": number, "method": method, "params": params}) + chr(10))
    tools.stdin.flush()
    return json.loads(tools.stdout.readline())["result"]


ask(1, "initialize", {})
out = {"tools": [t["name"] for t in ask(2, "tools/list", {})["tools"]]}
for part in ask(3, "tools/call", {"name": "observe", "arguments": {}})["content"]:
    if part["type"] == "image":
        out["picture"] = list(struct.unpack(">II", base64.b64decode(part["data"])[16:24]))
    else:
        # every text part: observe may add the active window's controls after the eye's description (N-612)
        out["said"] = out["said"] + chr(10) + part["text"] if "said" in out else part["text"]
if len(sys.argv) > 1:
    seen = ask(4, "tools/call", {"name": "look", "arguments": {}})["content"]
    out["looked"] = "picture" if any(p["type"] == "image" for p in seen) else seen[0]["text"]
print("MCP " + json.dumps(out))
tools.stdin.close()
tools.wait(10)
"""

# A stand-in for the local eye model: it answers every question the same way, so what is checked is that the AI's tools
# ask it and hand on its words instead of a picture. Run as root, which names it the system's eye.
STAND_IN_EYE = r"""import json
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer


class Eye(BaseHTTPRequestHandler):
    def do_POST(self):
        self.rfile.read(int(self.headers["Content-Length"]))
        body = json.dumps({"message": {"content": "A stand-in screen."}, "done": True}).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


HTTPServer(("127.0.0.1", int(sys.argv[1]) if len(sys.argv) > 1 else 11435), Eye).serve_forever()
"""
# the system's eye is the stand-in, and the person keeps pictures to themselves
EYE_ON = r"""python3 /tmp/standin_eye.py >/dev/null 2>&1 &
echo $! > /tmp/standin_eye.pid
mkdir -p /etc/nisse
printf 'kind = "ollama"
base_url = "http://127.0.0.1:11435"
model = "stand-in"
' > /etc/nisse/eye.toml
H=/home/$NAME
U mkdir -p $H/.config/nisse
[ ! -f $H/.config/nisse/backends.toml ] || cp -p $H/.config/nisse/backends.toml /tmp/backends.keep
printf 'main = "max"
eye_pictures = false

[[backends]]
name = "max"
kind = "max"
' | U tee $H/.config/nisse/backends.toml >/dev/null
sleep 1"""
# nisse's own model server: with its mark in place, only the service's account may answer on its port. Run as root,
# after EYE_ON, once with the person's program on the port and once with the service's account there.
OWN_EYE = r"""mkdir -p /opt/ollama
echo check >/opt/ollama/.nisse-version
chmod -R a+rX /opt/ollama /tmp/standin_eye.py /etc/nisse/eye.toml
sed -i 's/11435/11434/' /etc/nisse/eye.toml
on_port() { ss -Hltnp "src 127.0.0.1:11434" | grep -o 'pid=[0-9]*' | cut -d= -f2; }
asked() { sleep 2; U python3 /tmp/mcp.py; kill $(on_port); sleep 1; }
AS python3 /tmp/standin_eye.py 11434 >/dev/null 2>&1 &
asked
[ "$WHO" = last ] && rm -rf /opt/ollama
true"""

EYE_OFF = r"""kill $(cat /tmp/standin_eye.pid)
rm -f /etc/nisse/eye.toml
H=/home/$NAME
if [ -f /tmp/backends.keep ]; then cp -p /tmp/backends.keep $H/.config/nisse/backends.toml; else rm -f $H/.config/nisse/backends.toml; fi"""

# A real remote login of the person (to the machine's own address: logind does not count one to localhost as remote).
REMOTE_LOGIN = r"""systemctl start sshd
H=/home/$NAME
U mkdir -p -m 700 $H/.ssh
U ssh-keygen -q -t ed25519 -N '' -f $H/.ssh/check </dev/null
U sh -c "cat $H/.ssh/check.pub >> $H/.ssh/authorized_keys; chmod 600 $H/.ssh/authorized_keys"
ADDRESS=$(ip -4 -o addr show scope global | awk '{print $4}' | cut -d/ -f1 | head -1)
U ssh -f -n -i $H/.ssh/check -o StrictHostKeyChecking=no -o BatchMode=yes $NAME@$ADDRESS sleep 180
sleep 3
for s in $(loginctl show-user $(id -u $NAME) -p Sessions --value); do
    echo "REMOTE $(loginctl show-session $s -p Remote --value)"
done"""
SWITCH = "U busctl --user call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1"
TRAY_TIP = "U busctl --user get-property org.nisse.Panel /StatusNotifierItem org.kde.StatusNotifierItem ToolTip"

# A second virtual mouse stands in for the person: the service must let it come first, and only it (not its own devices).
STAND_IN = r"""import fcntl, json, os, struct, subprocess, time


def control(direction, number, size):
    return (direction << 30) | (size << 16) | (ord("U") << 8) | number


mouse = os.open("/dev/uinput", os.O_WRONLY)
# event types, the left button, and relative x and y: what makes it a mouse
for number, value in ((100, 1), (101, 0x110), (100, 2), (102, 0), (102, 1)):
    fcntl.ioctl(mouse, control(1, number, 4), value)
fcntl.ioctl(mouse, control(1, 3, 92), struct.pack("HHHH80sI", 3, 1, 1, 1, b"Stand-in Person Mouse", 0))
fcntl.ioctl(mouse, control(0, 1, 0))


def screen(*args):
    out = subprocess.run(["nisse-screen", *args], capture_output=True, text=True).stdout
    for line in out.splitlines():
        if line.startswith('{"id":'):
            reply = json.loads(line)
            return "ok" if reply["ok"] else reply["error"]["kind"]
    return None


screen("observe")
time.sleep(5)                       # the new device is there, and the service looks for new ones
found = {"before": screen("act", "move", "600", "400")}
for _ in range(5):
    os.write(mouse, struct.pack("llHHi", 0, 0, 2, 0, 3) + struct.pack("llHHi", 0, 0, 0, 0, 0))
    time.sleep(0.1)
found["during"] = screen("act", "move", "500", "400")
found["looking"] = screen("observe")
time.sleep(4)
found["after"] = screen("act", "move", "600", "400")
print("PERSON " + json.dumps(found))
"""

# Run as the person: takes every connection the account may hold and sits on them.
HOLD = r"""import socket, time
held = []
for _ in range(8):
    s = socket.socket(socket.AF_UNIX)
    s.connect("/run/nisse-screen/sock")
    s.sendall(b'{"id":1,"op":"ping"}' + bytes([10]))
    if s.recv(200):
        held.append(s)
print("HELD" if len(held) == 8 else "NOT-HELD", flush=True)
time.sleep(25)
"""

# Switched to the second layout (German), characters that sit elsewhere than on the first must still arrive.
SECOND = r"""K="U busctl --user call org.kde.keyboard /Layouts org.kde.KeyboardLayouts"
$K setLayout u 1 >/dev/null
echo "GROUP $($K getLayout)"
box
printf 'yz@' | nisse-screen act type --text-stdin >/dev/null
nisse-screen act key --key Return >/dev/null
sleep 3
echo "TYPED $(cat /tmp/box.out)"
$K setLayout u 0 >/dev/null"""

# Asks the screen service for a picture through whatever socket it is given: here one forwarded over SSH.
ASK = r"""import socket, sys
s = socket.socket(socket.AF_UNIX)
s.settimeout(60)
s.connect(sys.argv[1])
s.sendall(b'{"id":1,"op":"observe"}' + bytes([10]))
print(s.makefile().readline().strip())
"""

# The person saves their login password under a name in their wallet (N-706: nisse's secrets) and the AI's tools type it
# by that name, both as the person; the value is looked up in the wallet by the tools, never kept by the service.
SAVED = r"""U nisse-secrets store unlock </tmp/pw >/dev/null 2>&1
echo "LIST $(U nisse-secrets ledger)"
U nisse-screen observe >/dev/null
# review N-812d: the command line refuses it (it cannot check what has the focus); the AI's screen tools type it on the lock screen
if U nisse-screen act password --name unlock >/dev/null 2>&1; then echo "CLI ok"; else echo "CLI refused"; fi
U python3 /tmp/ctl_mcp.py /tmp/saved.json
if [ -e /var/lib/nisse-screen/passwords ]; then echo "STORE old"; else echo "STORE wallet"; fi
LOG() { journalctl -u nisse-screen -b --no-pager; }
if LOG | grep -qF -f /tmp/pw; then echo "LEAK yes"; else echo "LEAK no"; fi
rm -f /tmp/pw
if LOG | grep -q 'act password name=unlock'; then echo "AUDIT yes"; else echo "AUDIT no"; fi
"""

# Sets up OVER (a command in a real remote login of the person) and FORWARDED (the socket forwarded over SSH). The key
# is the one REMOTE_LOGIN made.
SSH = r"""H=/home/$NAME
ADDRESS=$(ip -4 -o addr show scope global | awk '{print $4}' | cut -d/ -f1 | head -1)
SSH_AS="ssh -i $H/.ssh/check -o StrictHostKeyChecking=no -o BatchMode=yes"
OVER() { U $SSH_AS -n $NAME@$ADDRESS "$@"; }
FORWARDED() {
    rm -f /tmp/fwd.sock
    U $SSH_AS -f -n -o ExitOnForwardFailure=yes -L /tmp/fwd.sock:/run/nisse-screen/sock $NAME@$ADDRESS sleep 40
    sleep 2
    U python3 /tmp/ask.py /tmp/fwd.sock
}
"""


def printed(output, tag):
    """The JSON a guest script printed on its `tag` line, or nothing."""
    for line in output.splitlines():
        if line.startswith(tag + " {"):
            try:
                return json.loads(line[len(tag) + 1:])
            except ValueError:
                break
    return {}


def mcp_answer(output):
    """What the tools client printed, or nothing."""
    return printed(output, "MCP")


def printed_list(output, tag):
    """The JSON list a guest script printed on its `tag` line (the AI's screen tools' answers), or None."""
    for line in output.splitlines():
        if line.startswith(tag + " ["):
            try:
                got = json.loads(line[len(tag) + 1:])
            except ValueError:
                return None
            return got if got else None
    return None


def act_result(answer):
    """"ok", the kind of refusal, or None when the service gave no answer."""
    if answer is None:
        return None
    return "ok" if answer.get("ok") else answer.get("error", {}).get("kind")


def reply(output):
    """The service's reply among what the console printed, or None."""
    for line in output.splitlines():
        start = line.find('{"id":')
        if start >= 0:
            try:
                return json.loads(line[start:].strip())
            except ValueError:
                continue
    return None


def forwarded_socket_log(line):
    """A line the forwarded socket leaves on Fedora 44: sshd's domain only logs there (permissive=1), nothing is blocked.
    Once Fedora enforces it the forwarded socket stops working, and the check says so."""
    ours = 'path="/run/nisse-screen/sock"' in line or ('name="sock"' in line and "tclass=sock_file" in line)
    return ours and "sshd_session_t" in line and "permissive=1" in line


def unexpected_denials(text):
    """The denials that should not be there; the whole text when it does not look like a search that ran."""
    if "<no matches>" in text:
        return ""
    denials = [line for line in text.splitlines() if "avc:" in line]
    if not denials:
        return text or "no answer"
    return chr(10).join(line for line in denials if not forwarded_socket_log(line))


def line_after(output, tag):
    """The rest of the guest's line that starts with `tag`, or nothing."""
    for line in output.splitlines():
        if line.startswith(tag + " "):
            return line[len(tag) + 1:].strip()
    return ""


def judge(facts):
    """The problems of a run (empty when it passed). Anything a run did not get to is a problem, never a pass."""
    problems = []
    if "Dvorak" not in (facts.get("layouts") or ""):
        problems.append(f"the desktop did not take the variant layout, so typing under it is unchecked: {facts.get('layouts')}")
    if facts.get("second") != {"group": "u 1", "typed": "yz@"}:
        problems.append(f"typing under the second layout of two was wrong or not reached: {facts.get('second')}")
    own = facts.get("own_eye") or {}
    if "another program" not in (own.get("squatter") or "") or "A stand-in screen." not in (own.get("service") or ""):
        problems.append(f"nisse's own eye was not told apart from another program on its port: {own}")
    if facts.get("socket_cloexec") is not True:
        problems.append("the programs the service starts are handed its socket, or that was not looked at")
    if facts.get("midway") != "approval_waiting":
        problems.append(f"an approval asked while the AI was typing did not stop it: {facts.get('midway')}")
    if facts.get("full") != {"held": True, "stopped": True}:
        problems.append(f"the kill switch did not get in with every connection of the account taken: {facts.get('full')}")
    if facts.get("broke"):
        problems.append("stage " + facts["broke"])
    steps = facts.get("steps", [])
    for name, answer in steps:
        if answer is None:
            problems.append(f"setup step {name}: the service gave no answer")
        elif not answer.get("ok"):
            error = answer.get("error", {})
            problems.append(f"setup step {name}: refused ({error.get('kind')}: {error.get('message')})")
        elif answer.get("result", {}).get("no_effect"):
            problems.append(f"setup step {name}: nothing changed on the screen")
    if len(steps) < len(SETUP_STEPS):
        problems.append(f"the setup stopped after {len(steps)} of {len(SETUP_STEPS)} steps")
    if not facts.get("setup_done"):
        problems.append("the setup was not marked done")
    if facts.get("after_setup") != "greeter":
        problems.append("the login screen did not follow the setup")
    login = facts.get("login") or {}
    if (login.get("Class"), login.get("Type"), login.get("Name")) != ("user", "wayland", facts.get("user")):
        problems.append("the typed password did not login to a desktop session")
    if facts.get("locked_before") != "yes":
        problems.append("the session did not lock")
    if facts.get("locked_after") != "no":
        problems.append("the typed password did not unlock the screen")
    if facts.get("typed") != facts.get("sent") or not facts.get("sent"):
        problems.append(f"what was typed arrived as {facts.get('typed')!r}")
    if not facts.get("ctrl_held_at_kill"):
        problems.append("the service was not killed while Ctrl was held, so held keys are unchecked")
    if facts.get("after_kill") != "a":
        problems.append(f"after the kill a plain a arrived as {facts.get('after_kill')!r}")
    if facts.get("tools_listed") != ["observe", "look", "act"]:
        problems.append(f"the AI's tools were not listed: {facts.get('tools_listed')}")
    if facts.get("tools_picture") != [1280, 800]:
        problems.append(f"the AI's observe got no picture of the screen: {facts.get('tools_picture')}")
    if "stopped" not in (facts.get("stopped_said") or ""):
        problems.append(f"the kill switch did not stop the tools: {facts.get('stopped_said')!r}")
    if facts.get("person_release") != "not_allowed":
        problems.append("the person's own program was able to release the stop themselves (or was not answered)")
    if not facts.get("remote_open"):
        problems.append("no remote login was open at the release, so that case is unchecked")
    if facts.get("after_release") != [1280, 800]:
        problems.append("the tools could not see again after the release")
    eye = facts.get("eye") or {}
    if not eye:
        problems.append("the local eye was not asked")
    else:
        if "locate" not in (eye.get("tools") or []):
            problems.append(f"the AI was not offered locate with a local eye: {eye.get('tools')}")
        if "A stand-in screen." not in (eye.get("said") or "") or eye.get("picture"):
            problems.append(f"with a local eye, observe did not answer with its description alone: {eye.get('said')!r}")
        if "not_allowed" not in (eye.get("looked") or ""):
            problems.append(f"with pictures off, look was not refused: {eye.get('looked')!r}")
    person = facts.get("person") or {}
    if person.get("before") != "ok":
        problems.append(f"the AI could not act before the stand-in person moved: {person.get('before')}")
    if person.get("during") != "person_active":
        problems.append(f"input from a second device did not pause the AI: {person.get('during')}")
    if person.get("looking") != "ok":
        problems.append(f"the AI could not look while the person was active: {person.get('looking')}")
    if person.get("after") != "ok":
        problems.append(f"the AI was not let back after the person stopped: {person.get('after')}")
    approval = facts.get("approval") or {}
    if approval.get("acting") != "approval_waiting":
        problems.append(f"a waiting approval did not stop the AI from clicking: {approval.get('acting')}")
    if approval.get("looking") != "ok":
        problems.append(f"the AI could not look while an approval waited: {approval.get('looking')}")
    if approval.get("after") != "ok":
        problems.append(f"the AI was not let back after the answer to the approval: {approval.get('after')}")
    if approval.get("daemon_gone") != "ok":
        problems.append(f"the AI was still held after the daemon stopped with one waiting: {approval.get('daemon_gone')}")
    saved = facts.get("saved") or {}
    if saved.get("names") != ["unlock"]:
        problems.append(f"the saved password was not listed: {saved.get('names')}")
    if saved.get("act") != "ok":
        problems.append(f"the saved password was not typed: {saved.get('act')}")
    if saved.get("cli") != "refused":
        problems.append(f"the command line typed a saved password (it checks no focus): {saved.get('cli')}")
    if saved.get("store") != "wallet":
        problems.append(f"the old root-only password store is still there: {saved.get('store')}")
    if saved.get("leak") != "no":
        problems.append("the saved password is in the service's log, or the log was not searched")
    if saved.get("audit") != "yes":
        problems.append("the service's log does not name the saved password that was used")
    remote = facts.get("remote") or {}
    if remote.get("off") != "not_allowed":
        problems.append(f"a remote login with Remote Screen Control off got: {remote.get('off')}")
    if remote.get("forward_off") != "not_allowed":
        problems.append(f"a forwarded socket got in with the choice off: {remote.get('forward_off')}")
    if remote.get("on") != "ok":
        problems.append(f"a remote login was refused with the choice on: {remote.get('on')}")
    if remote.get("forward_on") != "ok":
        problems.append(f"the forwarded socket did not work with the choice on: {remote.get('forward_on')}")
    if remote.get("status") != "true":
        problems.append(f"the choice's status, asked by the person, said: {remote.get('status')}")
    indicator = facts.get("indicator") or {}
    if indicator.get("use") is not True:
        problems.append("the daemon did not say the screen was in use")
    if "AI Is Using the Screen" not in (indicator.get("tooltip") or ""):
        problems.append(f"the tray did not say the AI was using the screen: {indicator.get('tooltip')!r}")
    if indicator.get("idle") is not False:
        problems.append("the screen was still said to be in use well after the AI stopped")
    denied = unexpected_denials(facts.get("denials", ""))
    if denied:
        problems.append("SELinux denials (or the search did not run): " + denied[-300:])
    return problems


# Whether each stage got where the next one starts from.
PASSED = {
    "setup": lambda facts: len(facts.get("steps", [])) == len(SETUP_STEPS) and bool(facts.get("setup_done"))
    and facts.get("after_setup") == "greeter",
    "login": lambda facts: (facts.get("login") or {}).get("Class") == "user",
    "lock": lambda facts: facts.get("locked_before") == "yes" and facts.get("locked_after") == "no",
    "typing": lambda facts: True,
    "tools": lambda facts: True,
    "person": lambda facts: True,
    "remote": lambda facts: True,
}


def run_stages(stages, facts, say=print):
    """Runs (name, do, passed) in order and stops after the first that did not pass: what follows would act on the
    wrong screen, and could type a password into it."""
    for name, do, passed in stages:
        try:
            do()
        except Exception as error:        # a stage that breaks is a result of the check, not a crash of it
            # without the console's tail: it can hold what was typed at the login
            facts["broke"] = f"{name} ({type(error).__name__}: {str(error).split('; tail:')[0]})"
            say(f"stage failed: {facts['broke']}")
            return
        if not passed(facts):
            say(f"stage failed: {name}")
            return
        say(f"stage done: {name}")


class Guest:
    """A root shell on the serial console. Scripts run detached from the terminal, so nothing can wait for a key."""

    def __init__(self, vm, user, password, say=print):
        self.vm, self.user, self.password, self.say = vm, user, password, say
        firstboot_check.login(vm, user, password)
        vm.send("S -v && sudo -i\n")
        time.sleep(6)
        vm.run("true", 60)

    def run(self, script, timeout=300):
        self.vm.put("/tmp/check.sh", (GUEST + f"NAME={self.user}\n" + script + "\n").encode())
        self.vm.run("setsid -w bash /tmp/check.sh </dev/null >/tmp/check.out 2>&1", timeout)
        output = self.vm.run("cat /tmp/check.out", 60)[0].replace(self.password, "***")
        # the console echoes the command; what follows it is the script's own output
        return output.split("cat /tmp/check.out", 1)[-1].replace("\r", "")

    def marked(self, script, timeout=300):
        """The text SCRIPT prints between two markers, so that no prompt or echo is taken for it."""
        output = self.run(f"echo '<<<'\n{script}\necho\necho '>>>'", timeout)
        return output.split("<<<\n", 1)[-1].rsplit("\n>>>", 1)[0].rstrip("\n")

    def screen(self, command):
        return reply(self.run(f"nisse-screen {command}"))

    def type_password(self):
        self.vm.put("/tmp/pw", self.password.encode())
        self.run("nisse-screen act type --text-stdin </tmp/pw >/dev/null; nisse-screen act key --key Return >/dev/null; rm -f /tmp/pw")

    def active(self):
        """The properties of the session on the screen."""
        text = self.marked("loginctl show-session $(SESSION) -p Class -p Type -p Name -p LockedHint")
        return dict(line.split("=", 1) for line in text.splitlines() if "=" in line)


def walk(guest, facts, say):
    vm = guest.vm
    guest.screen("observe")
    for number, (name, command) in enumerate(SETUP_STEPS):
        vm.shot(f"{number:02d}-{name}.png")
        answer = guest.screen(command)
        facts["steps"].append((name, answer))
        say(f"setup: {name}")
        if answer is None or not answer.get("ok") or answer.get("result", {}).get("no_effect"):
            return
    time.sleep(40)
    facts["setup_done"] = guest.marked("[ -e /etc/nisse-setup-done ] && echo yes").endswith("yes")
    facts["after_setup"] = guest.active().get("Class")


def log_in(guest, facts):
    guest.run(VARIANT)
    guest.screen("observe")
    guest.screen("act click 640 400")        # the clock gives way to the password box
    time.sleep(3)
    guest.vm.shot("20-login.png")
    guest.screen("observe")
    guest.type_password()
    time.sleep(40)
    facts["login"] = guest.active()
    guest.vm.shot("21-desktop.png")
    facts["layouts"] = guest.marked("U busctl --user call org.kde.keyboard /Layouts org.kde.KeyboardLayouts getLayoutsList")


def lock_and_unlock(guest, facts):
    guest.run("loginctl lock-session $(SESSION)")
    time.sleep(8)
    facts["locked_before"] = guest.active().get("LockedHint")
    guest.screen("observe")
    guest.screen("act click 640 400")
    time.sleep(2)
    guest.vm.shot("30-lock.png")
    guest.vm.put("/tmp/pw", guest.password.encode())
    guest.vm.put("/tmp/ctl_mcp.py", controls_check.CLIENT.encode())
    guest.vm.put("/tmp/saved.json", json.dumps([["observe", {}], ["act", {"kind": "password", "name": "unlock"}]]).encode())
    said = guest.run(SAVED)
    facts["locked_after"] = guest.active().get("LockedHint")
    listed = printed(said, "LIST") or {}
    typed = printed_list(said, "MCP")
    facts["saved"] = {"names": listed.get("nisse"),
                      "act": None if typed is None else ("refused: " + " ".join(typed[-1]["text"]) if typed[-1]["error"] else "ok"),
                      **{key: line_after(said, key.upper()) for key in ("cli", "store", "leak", "audit")}}


def type_and_kill(guest, facts):
    guest.vm.put("/tmp/sent", (TYPED + "\n").encode())
    guest.vm.put("/tmp/kill.py", KILL_WHILE_HELD.encode())
    facts["typed"] = guest.marked("box; nisse-screen act type --text-stdin </tmp/sent >/dev/null; "
                                  "nisse-screen act key --key Return >/dev/null; sleep 3; cat /tmp/box.out")
    guest.vm.shot("40-typed.png")
    said = guest.run(SECOND)
    facts["second"] = {"group": line_after(said, "GROUP"), "typed": line_after(said, "TYPED")}
    # A first act makes the devices exist, so that the watcher can open the keyboard before the drag.
    held = guest.marked("nisse-screen observe >/dev/null; nisse-screen act move 640 400 >/dev/null; python3 /tmp/kill.py")
    facts["ctrl_held_at_kill"] = held.endswith("HELD") and not held.endswith("NOT-HELD")
    facts["after_kill"] = guest.marked("box; printf a | nisse-screen act type --text-stdin >/dev/null; "
                                       "nisse-screen act key --key Return >/dev/null; sleep 3; cat /tmp/box.out")


def use_tools(guest, facts):
    """The AI's tools in the person's session, and the kill switch over them."""
    # the service is running by now: the socket systemd handed it must close in whatever it starts (0o2000000)
    flags = guest.marked("grep ^flags: /proc/$(systemctl show -p MainPID --value nisse-screen)/fdinfo/3 | awk '{print $2}'")
    facts["socket_cloexec"] = bool(int(flags.strip() or "0", 8) & 0o2000000)
    guest.vm.put("/tmp/mcp.py", MCP_CLIENT.encode())

    def client():
        return mcp_answer(guest.run("U python3 /tmp/mcp.py"))

    first = client()
    facts["tools_listed"], facts["tools_picture"] = first.get("tools"), first.get("picture")
    guest.run(f"{SWITCH} EngageKillSwitch ss desktop check")
    facts["stopped_said"] = client().get("said")
    refusal = reply(guest.run("U nisse-screen stop off")) or {}
    facts["person_release"] = refusal.get("error", {}).get("kind")
    facts["remote_open"] = "REMOTE yes" in guest.run(REMOTE_LOGIN).splitlines()
    guest.run(f"{SWITCH} ReleaseKillSwitch s desktop")
    facts["after_release"] = client().get("picture")
    # a local eye: the same tools, answering with its words
    guest.vm.put("/tmp/standin_eye.py", STAND_IN_EYE.encode())
    guest.run(EYE_ON)
    facts["eye"] = mcp_answer(guest.run("U python3 /tmp/mcp.py look"))
    service = "setpriv --reuid=nisse-ollama --regid=nisse-ollama --clear-groups"
    facts["own_eye"] = {
        who: mcp_answer(guest.run(f"WHO={when}\n" + OWN_EYE.replace("AS ", f"{account} "))).get("said")
        for who, account, when in (("squatter", "U", "first"), ("service", service, "last"))
    }
    guest.run(EYE_OFF)


def first_come(guest, facts):
    """The person before the AI, no pressing while an approval waits, and the indicator while the AI acts."""
    guest.vm.put("/tmp/stand_in.py", STAND_IN.encode())
    facts["person"] = printed(guest.run("python3 /tmp/stand_in.py"), "PERSON")

    def act(x):
        return act_result(guest.screen(f"act move {x} 400"))

    asked = guest.marked(f'{SWITCH} RequestApproval sssss "" check Bash "screen check" ""')
    ident = asked.split('"')[1] if asked.count('"') >= 2 else ""
    time.sleep(2)
    approval = {"acting": act(500), "looking": act_result(guest.screen("observe"))}
    guest.run(f"{SWITCH} Deny sss {ident} desktop check")
    time.sleep(2)
    approval["after"] = act(600)
    # One left waiting when the daemon stops (as it does at sign-out) must not stay in the AI's way.
    asked = guest.marked(f'{SWITCH} RequestApproval sssss "" check Bash "screen check" ""')
    left = asked.split('"')[1] if asked.count('"') >= 2 else ""
    time.sleep(2)
    guest.run("U systemctl --user stop nisse-daemon")
    time.sleep(2)
    approval["daemon_gone"] = act(500)
    guest.run(f"U systemctl --user start nisse-daemon; sleep 2; {SWITCH} Deny sss {left} desktop check")
    time.sleep(3)
    facts["approval"] = approval

    # one asked while the AI is typing: capitals in turns are slow to type, so it arrives in the middle
    guest.vm.put("/tmp/long", ("aA" * 250).encode())
    said = guest.run(f"""box
nisse-screen act type --text-stdin </tmp/long >/tmp/midway & TYPING=$!
sleep 3
{SWITCH} RequestApproval sssss "" check Bash "screen check" "" >/tmp/asked
# the input box is a job of this script too, and does not end by itself
wait $TYPING
cat /tmp/midway
pkill kdialog
{SWITCH} Deny sss "$(cut -d'"' -f2 /tmp/asked)" desktop check""")
    facts["midway"] = act_result(reply(said))
    time.sleep(2)

    # the daemon's word of the kill switch, with the account's own connections all taken
    guest.vm.put("/tmp/hold.py", HOLD.encode())
    said = guest.run(f"""U python3 /tmp/hold.py >/tmp/held & sleep 4
cat /tmp/held
{SWITCH} EngageKillSwitch ss desktop check
sleep 1
[ -e /var/lib/nisse-screen/stop/$(id -u $NAME) ] && echo STOPPED
wait
{SWITCH} ReleaseKillSwitch s desktop
sleep 3""")
    lines = said.split()
    facts["full"] = {"held": "HELD" in lines, "stopped": "STOPPED" in lines}

    guest.run("U busctl --user call org.nisse.Panel /org/nisse/Panel org.nisse.Panel Show")
    time.sleep(8)                    # the sidebar is open, and the last act's mark has run out
    act(700)
    use = guest.marked(f"{SWITCH} GetScreenUse")
    tooltip = guest.marked(TRAY_TIP)
    guest.screen("act move 400 400")
    guest.vm.shot("50-indicator.png")
    time.sleep(8)
    idle = guest.marked(f"{SWITCH} GetScreenUse")
    said = {"b true": True, "b false": False}
    facts["indicator"] = {"use": said.get(use.strip()), "tooltip": tooltip.strip(), "idle": said.get(idle.strip())}


def from_afar(guest, facts):
    """Remote Screen Control over the lock screen is opened with a password saved and typed by name; a real SSH login and a forwarded socket: off, then on."""
    guest.vm.put("/tmp/ask.py", ASK.encode())

    def asked(script):
        return act_result(reply(guest.run(SSH + script)))

    remote = {"off": asked("OVER nisse-screen observe"), "forward_off": asked("FORWARDED")}
    guest.run("nisse-choices set screen-remote true && nisse-choices apply --id screen-remote")
    remote["on"] = asked("OVER nisse-screen observe")
    remote["forward_on"] = asked("FORWARDED")
    remote["status"] = guest.marked("U /usr/libexec/nisse/nisse-screen-remote status").strip()
    facts["remote"] = remote
    facts["denials"] = guest.marked("ausearch -m avc -ts boot 2>&1 | grep -E 'avc:|<no matches>' | tail -30")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the overlay and the screenshots")
    ap.add_argument("--rpms", help="a folder of RPMs to install in the guest first")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"screen_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    facts = {"user": user, "sent": TYPED, "steps": []}

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)

    def say(text):
        print(text, flush=True)

    vm = start()
    try:
        if args.rpms:
            firstboot_check.login(vm, user, password)
            firstboot_check.install_rpms(vm, args.rpms)
            vm.close()              # a guest restart hangs under WHPX (N-307): power-cycle
            time.sleep(3)
            vm = start()
        guest = Guest(vm, user, password)
        time.sleep(30)              # the setup is still starting when the console is ready
        stages = {"setup": lambda: walk(guest, facts, say), "login": lambda: log_in(guest, facts),
                  "lock": lambda: lock_and_unlock(guest, facts), "typing": lambda: type_and_kill(guest, facts),
                  "tools": lambda: use_tools(guest, facts), "person": lambda: first_come(guest, facts),
                  "remote": lambda: from_afar(guest, facts)}
        run_stages([(name, do, PASSED[name]) for name, do in stages.items()], facts, say)
    finally:
        vm.close()
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print("PASS: nisse-screen walked the setup, logged in, unlocked with a saved password, typed exactly under a variant layout and a second one and left no key held; the AI's tools "
          "saw the screen and the kill switch stopped them; the person and a waiting approval came first (even mid-typing and with every connection taken), the tray said "
          "when the screen was in use; remote use only with Remote Screen Control on")
    return 0


if __name__ == "__main__":
    sys.exit(main())
