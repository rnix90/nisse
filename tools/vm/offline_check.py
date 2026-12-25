# SPDX-License-Identifier: GPL-2.0-or-later
"""N-923f: a computer with 4 GB that has never been online asks its packed-in model a question, through the nisse daemon, with the network cable pulled. Prints the times and the
memory for docs/local-model.md. The live system is the harder case: what it writes sits in memory too.

Usage: python tools/vm/offline_check.py ISO OUTDIR(no spaces) NSROOT.tgz [CORES] [MEGABYTES]   (NSROOT.tgz: the usr/ trees of nisse-daemon and nisse-local-model)
The word own in the tarball's place judges the image's own files.
"""
import functools
import http.server
import json
import shutil
import sys
import tempfile
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402
import ownfiles  # noqa: E402

BUS = "busctl --user --json=short call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1"
MEMORY = ("free -m | awk '/^Mem/{print \"used\",$3,\"available\",$7} /^Swap/{print \"swap\",$3,\"of\",$2}' | tr '\\n' ' ';"
          " cat /sys/fs/cgroup/system.slice/nisse-local-model.service/memory.current /sys/fs/cgroup/system.slice/nisse-local-model.service/memory.peak 2>/dev/null"
          " | awk '{printf \"%d MB \", $1/1048576}'")
failed = 0


def say(*what):
    print("[offline_check]", *(str(w).encode("ascii", "backslashreplace").decode() for w in what), flush=True)


def check(name, good, seen=""):
    global failed
    failed += 0 if good else 1
    say("ok  " if good else "FAIL", name, "" if good else seen)


def main(iso, out, tarball, cores="2", mem="4096"):
    serve = Path(tempfile.mkdtemp(prefix="ofserve"))
    shutil.copy(ownfiles.tarball(tarball, "home"), serve / "ns.tgz")
    server = http.server.ThreadingHTTPServer(("0.0.0.0", 8768), functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(serve)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    vm = livevm.Vm(iso, out, mem=int(mem), extra_args=("-smp", cores))
    sh = vm.detached

    def ask(session, text):
        """Sends a question and follows its events: (the answer, seconds to the first word, seconds to the end, least memory available)."""
        after = json.loads(json.loads(sh(f"{BUS} EventsSince stu {session} 0 0"))["data"][0])["last_seq"]
        start = time.time()
        sh(f"{BUS} SendMessage ss {session} '{text}'")
        words, first, least = "", None, 10**9
        while time.time() - start < 900:
            page = json.loads(json.loads(sh(f"{BUS} EventsSince stu {session} {after} 0"))["data"][0])
            for e in page["events"]:
                after = e["seq"]
                if e["type"] == "chunk":
                    words += e["text"]
                    if first is None and not e["text"].startswith("Working offline"):
                        first = time.time() - start
                elif e["type"] == "error":
                    return f"ERROR {e['message']}", first, time.time() - start, least
                elif e["type"] == "done":
                    return words, first, time.time() - start, least
            least = min(least, int(sh("awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo").strip()))
        return f"TIMEOUT {words}", first, 900, least

    try:
        vm.login()
        vm.prepare_session(600)
        vm.sh("curl -sf http://10.0.2.2:8768/ns.tgz -o /tmp/ns.tgz; mkdir -p ~/ns && tar xzf /tmp/ns.tgz -C ~/ns; rm /tmp/ns.tgz", 300)
        say("units:", sh("cd ~/ns/usr && sudo -n cp lib/systemd/system/nisse-local-model* /usr/lib/systemd/system/ && sudo -n cp libexec/nisse/nisse-local-model-* /usr/libexec/nisse/"
                         " && sudo -n restorecon -RF /usr/libexec/nisse /usr/lib/systemd/system && sudo -n systemctl daemon-reload && sudo -n systemctl restart nisse-local-model.socket; echo $?; getenforce").split())
        vm.monitor("set_link n0 off")
        time.sleep(15)
        say("computer:", sh("grep -m1 'model name' /proc/cpuinfo; nproc; free -m | awk '/^Mem/{print $2}'").split("\n"))
        since = sh("date '+%Y-%m-%d %H:%M:%S'").strip()
        check("Claude Code is not here", "none" in sh("command -v claude || ls ~/.local/bin/claude 2>/dev/null || echo none"))
        online = sh("busctl --json=short get-property org.freedesktop.NetworkManager /org/freedesktop/NetworkManager org.freedesktop.NetworkManager Connectivity")
        check("there is no internet", '"data":4' not in online and '"data":0' not in online, online)
        for _ in range(5):
            sh("pkill -x nisse-daemon; sleep 1; true")
            vm.bg("$HOME/ns/usr/bin/nisse-daemon")
            time.sleep(4)
            if sh("readlink /proc/$(pgrep -x nisse-daemon | head -1)/exe").strip().startswith("/home/"):
                break
        # the picture for later, taken while the computer is quiet
        say("screen:", sh("spectacle -b -n -o /tmp/s.png 2>/dev/null; sleep 3; python3 -c \"from PIL import Image; im=Image.open('/tmp/s.png').convert('RGB'); im.thumbnail((800,800)); im.save('/tmp/s.png'); print(im.size)\"").strip())
        time.sleep(330)  # what the start of the session woke has gone back to sleep
        say("at rest:", sh(MEMORY).strip(), "server", sh("systemctl is-active nisse-local-model.service").strip())
        session = json.loads(sh(f"{BUS} NewSession"))["data"][0]
        answer, first, whole, least = ask(session, "What is the capital of France? Answer in one short sentence.")
        say(f"first question: first word {first and round(first)} s, done {round(whole)} s, least available {least} MB")
        say("answer:", answer)
        check("the local model answered", "Paris" in answer, answer)
        check("it said once that it is offline", answer.startswith("Working offline"), answer)
        say("while loaded:", sh(MEMORY).strip())
        answer, first, whole, least = ask(session, "And which river runs through that city?")
        say(f"second question: first word {first and round(first)} s, done {round(whole)} s, least available {least} MB")
        say("answer:", answer)
        check("it remembers the conversation", "Seine" in answer, answer)
        speed = json.loads(sh("curl -s -m 900 127.0.0.1:11436/api/chat -d '{\"model\":\"qwen3-vl:2b-instruct\",\"stream\":false,\"options\":{\"num_ctx\":4096},"
                              "\"messages\":[{\"role\":\"user\",\"content\":\"Write four sentences about the sea.\"}]}'", 960))
        rate = lambda n, t: round(speed[n] / (speed[t] / 1e9), 1)
        say(f"speed: reads {rate('prompt_eval_count', 'prompt_eval_duration')} and writes {rate('eval_count', 'eval_duration')} tokens a second, load {round(speed['load_duration'] / 1e9, 1)} s")
        # the Eye: the real screen, the size the screen tools send
        vm.put("/tmp/eye.py", b"""import base64, json, time, urllib.request
ask = {'model': 'qwen3-vl:2b-instruct', 'stream': False, 'options': {'num_ctx': 4096}, 'messages': [{'role': 'user', 'content': 'List the words you can read on this screen.', 'images': [base64.b64encode(open('/tmp/s.png','rb').read()).decode()]}]}
t = time.time()
r = json.load(urllib.request.urlopen(urllib.request.Request('http://127.0.0.1:11436/api/chat', json.dumps(ask).encode()), timeout=900))
print('seconds', round(time.time() - t), 'prompt tokens', r.get('prompt_eval_count'), 'answer:', r['message']['content'][:400])
""")
        seen = sh("python3 /tmp/eye.py", 960)
        say("picture:", seen.strip()[-600:])
        check("it reads the screen", "seconds" in seen and "Traceback" not in seen, seen)
        say("after the picture:", sh(MEMORY).strip())
        killed = sh("sudo -n journalctl -b -k --no-pager | grep -i 'out of memory\\|oom-kill' | tail -3; sudo -n journalctl -b -u systemd-oomd --no-pager | grep -i killed | tail -3")
        check("nothing was killed for want of memory", not killed.strip(), killed)
        denied = sh(f"sudo -n journalctl --since '{since}' --no-pager | grep -a 'avc:  denied' | head -5")
        check("SELinux refused nothing", not denied.strip(), denied)
        broken = sh("systemctl --failed --plain --no-legend --no-pager | grep -v mcelog")
        check("no service failed", not broken.strip(), broken)
        vm.shot("desktop.png")
        time.sleep(480)
        check("the server stops when nobody asks", sh("systemctl is-active nisse-local-model.service").strip() != "active")
        say("at rest again:", sh(MEMORY).strip())
        say("PASS" if not failed else f"{failed} FAILED")
    finally:
        server.shutdown()
        vm.close()


if __name__ == "__main__":
    main(*sys.argv[1:])
    sys.exit(1 if failed else 0)
