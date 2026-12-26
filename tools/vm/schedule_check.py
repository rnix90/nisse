# SPDX-License-Identifier: GPL-2.0-or-later
"""Live check of the Schedule box (N-940i): boots an ISO, watches a window that shows a calendar as text (Kate) and one that shows it only as a picture (Chromium, whose text
the accessibility bus does not get), and lets the packed-in model find the events. No calendar account, no network.

  1  the right events are in the Schedule, each on its own day at its own time; a colleague's PTO, lunch and a birthday are not
  2  the same from the picture
  3  Hide takes all of a repeating one away and it stays away; an event the person adds is there
  4  pictures of the box in the AI Native desktop, to look at

Usage: python tools/vm/schedule_check.py ISO OUTDIR(no spaces) NSROOT.tgz [MB]   (NSROOT.tgz: the usr/ trees of nisse-daemon and nisse-shell)
MB is the computer's memory, 4096 unless given: there the picture is not read while a browser is open, for want of memory. Use 6144 to see it read.
The word own in the tarball's place judges the image's own files.
"""
import datetime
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
failed = 0


def say(*what):
    print("[schedule_check]", *(str(w).encode("ascii", "backslashreplace").decode() for w in what), flush=True)


def check(name, good, seen=""):
    global failed
    failed += 0 if good else 1
    say("ok  " if good else "FAIL", name, "" if good else seen)


def week(today):
    """A calendar's week as (day, [(time, name, more)]), beginning tomorrow, and the events it should give as (date, start, end, title, repeats)."""
    days = [today + datetime.timedelta(days=n) for n in range(1, 6)]
    shown = [
        (days[0], [("10:00 AM - 11:00 AM", "Budget review", "Conference Room 4"), ("2:00 PM - 2:30 PM", "1:1 with Dana", "Repeats weekly")]),
        (days[1], [("All day", "Dana Reed - PTO", ""), ("9:00 AM - 9:30 AM", "Team sync", "Repeats every day"), ("12:00 PM - 1:00 PM", "Lunch", "")]),
        (days[2], [("All day", "Offsite in Boston", "")]),
        (days[3], [("All day", "Sam birthday", ""), ("4:00 PM - 5:00 PM", "Vendor webinar", "Repeats weekly")]),
        (days[4], []),
    ]
    wanted = {
        (days[0].isoformat(), "10:00", "11:00", "Budget review", False),
        (days[0].isoformat(), "14:00", "14:30", "1:1 with Dana", True),
        (days[1].isoformat(), "09:00", "09:30", "Team sync", True),
        (days[2].isoformat(), "", "", "Offsite in Boston", False),
        (days[3].isoformat(), "16:00", "17:00", "Vendor webinar", True),
    }
    return shown, wanted


def heading(day):
    return f"{day:%a} {day.day}"


def as_text(shown):
    return "\n".join("\n".join([heading(day)] + [line for event in events for line in event if line]) for day, events in shown) + "\n"


def as_page(shown):
    cells = "".join(
        f'<div style="border-left:1px solid #ccc;padding:8px"><b>{heading(day)}</b>'
        + "".join(f'<p style="background:#dbe8ff;padding:6px;margin:8px 0">{at}<br>{name}</p>' for at, name, _ in events) + "</div>"
        for day, events in shown)
    return ('<!doctype html><meta charset=ascii><title>Calendar</title><body style="font:15px sans-serif;margin:0;background:#fff;color:#111"><h2 style="margin:12px">Calendar</h2>'
            f'<div style="display:grid;grid-template-columns:repeat({len(shown)},1fr);height:600px;border-top:1px solid #ccc">{cells}</div>').encode()


def as_seen(entries, zone):
    """What ListEntries gave, in the form of `week`."""
    def clock(ms):
        return datetime.datetime.fromtimestamp(ms / 1000, zone).strftime("%H:%M") if ms else ""

    def day(e):
        return e["first_day"] if e["all_day"] else datetime.datetime.fromtimestamp(e["start_ms"] / 1000, zone).date().isoformat()
    return {(day(e), clock(e["start_ms"]), clock(e["end_ms"]), e["title"], e["recurring"]) for e in entries}


def main(iso, out, tarball, mem="4096"):
    serve = Path(tempfile.mkdtemp(prefix="scserve"))
    shutil.copy(ownfiles.tarball(tarball, "home"), serve / "ns.tgz")
    server = http.server.ThreadingHTTPServer(("0.0.0.0", 8770), functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(serve)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    vm = livevm.Vm(iso, out, mem=int(mem))
    sh = vm.detached

    def bus(call):
        text = sh(f"{BUS} {call}")
        try:
            return json.loads(text)["data"][0]
        except (ValueError, KeyError, IndexError):
            return text

    def entries(source=None):
        text = bus("ListEntries")
        return [e for e in (json.loads(text) if text.startswith("[") else []) if source is None or e["source"] == source]

    def wait_for(source, seconds):
        start = time.time()
        while time.time() - start < seconds and not entries(source):
            time.sleep(15)
        say(f"{source}: after {round(time.time() - start)} s")
        return entries(source)

    try:
        vm.login()
        vm.prepare_session(600)
        vm.sh("curl -sf http://10.0.2.2:8770/ns.tgz -o /tmp/ns.tgz; mkdir -p ~/ns && tar xzf /tmp/ns.tgz -C ~/ns; rm /tmp/ns.tgz", 300)
        if tarball != ownfiles.OWN:
            say("files:", sh("systemctl --user stop nisse-daemon.service; pkill -x nisse-daemon; cd ~/ns/usr && sudo -n cp bin/nisse-daemon /usr/bin/ && sudo -n cp -r lib64/qt6/qml/Nisse/Shell /usr/lib64/qt6/qml/Nisse/"
                             " && sudo -n cp -r share/nisse/shell /usr/share/nisse/ && sudo -n restorecon -RF /usr/bin/nisse-daemon /usr/lib64/qt6/qml/Nisse /usr/share/nisse/shell; echo $?", 120).split())
        sh("mkdir -p ~/.config/nisse/shell; echo on > ~/.config/nisse/shell/ai-native; systemctl --user daemon-reload; systemctl --user restart nisse-daemon.service; sleep 3; pgrep -x nisse-daemon", 60)
        now = sh("date '+%F %z'").split()
        today = datetime.date.fromisoformat(now[0])
        zone = datetime.datetime.strptime(now[1], "%z").tzinfo
        shown, wanted = week(today)
        sh(f"{BUS} SetCloudWatching b false")
        say("reads:", bus("GetWatchMode"))

        # one at a time: the model is slow here, and each reading should be judged by itself
        vm.put("/tmp/calendar.txt", as_text(shown).encode())
        vm.bg("kate --startanon /tmp/calendar.txt")
        time.sleep(20)
        vm.shot("text.png")
        read = sh("$HOME/ns/usr/bin/window_text org.kde.kate 2>&1", 60)
        say("the daemon reads:", read[:700].replace("\n", " / "))
        bus("WatchApp s org.kde.kate")
        seen = as_seen(wait_for("org.kde.kate", 900), zone)
        check("the window's events are in the Schedule, and nothing else", seen == wanted, f"missing {sorted(wanted - seen)}, too many {sorted(seen - wanted)}")

        webinar = next((e for e in entries() if e["title"] == "Vendor webinar"), None)
        if webinar:
            check("Hide is taken", bus(f"SetEntryHidden sb {webinar['id']} true") is True)
            check("and it is gone", not any(e["title"] == "Vendor webinar" for e in entries()))
        added = str(bus(f"AddEntry ssss Dentist {today + datetime.timedelta(days=1)} '3 PM' ''"))
        check("an event of the person's own is there", any(e["id"] == added and e["origin"] == "person" for e in entries()), added)

        sh("pkill -x kate; true")
        bus("UnwatchApp s org.kde.kate")
        # other names, so nothing is there already
        for_page = [(day, [(at, {"Budget review": "Hiring plan", "Team sync": "Sales call", "1:1 with Dana": "Checkup"}.get(name, name), more) for at, name, more in events]) for day, events in shown]
        vm.put("/tmp/calendar.html", as_page(for_page))
        vm.bg("chromium-browser --no-first-run --no-default-browser-check --password-store=basic --window-size=1200,760 --new-window file:///tmp/calendar.html")
        name = ""
        for _ in range(20):  # a browser's first start takes from 10 seconds to minutes on a busy host
            time.sleep(10)
            windows = sh("busctl --user --json=short call org.kde.KWin /WindowsRunner org.kde.krunner1 Match s chromium")
            uuid = windows.split("0_")[1].split('"')[0] if "0_" in windows else ""
            info = sh(f"busctl --user --json=short call org.kde.KWin /KWin org.kde.KWin getWindowInfo s '{uuid}'") if uuid else ""
            name = json.loads(info)["data"][0].get("desktopFile", {}).get("data", "") if info.startswith("{") else ""
            if name:
                break
        time.sleep(10)
        vm.shot("page.png")
        check("the browser's window is there to be watched", bool(name), windows[:200])
        bus(f"WatchApp s '{name}'")
        seen = {s[:4] for s in as_seen(wait_for(name, 400 if int(mem) < 5000 else 1500), zone)}
        want = {(d, s, e, t) for d, s, e, t in ((w[0], w[1], w[2], {"Budget review": "Hiring plan", "Team sync": "Sales call", "1:1 with Dana": "Checkup"}.get(w[3], w[3])) for w in wanted)
                if t not in ("Offsite in Boston", "Vendor webinar")}
        # those two are known from the other window (one of them hidden), and one meeting in two windows is one entry
        extra = {s for s in seen - want if s[3] not in ("Offsite in Boston", "Vendor webinar")}
        say(f"from the picture: {len(want & seen)} of {len(want)}, missed {sorted(want - seen)}")
        check("nothing the picture gave is wrong", not extra, f"too many {sorted(extra)}")
        held = "too little free memory" in sh("journalctl --user -u nisse-daemon -b --no-pager | grep 'free memory'")
        check("it missed one at most, or there was no memory for it and the log says so", len(want - seen) <= 1 or held, sh("journalctl --user -u nisse-daemon -b --no-pager | grep nisse-daemon: | tail -4"))
        say("held back for want of memory:", held)
        check("a calendar makes no messages", bus("""ListItems s '["new"]'""") == "[]", bus("""ListItems s '["new"]'"""))
        say("the daemon says:", sh("journalctl --user -u nisse-daemon -b --no-pager | tail -4"))

        sh("pkill chromium; true")
        sh("nisse-shell-mode set ai; true", 60)
        time.sleep(30)
        vm.shot("schedule.png")
        say("PASS" if not failed else f"{failed} FAILED")
    finally:
        server.shutdown()
        vm.close()


if __name__ == "__main__":
    main(*sys.argv[1:5])
    sys.exit(1 if failed else 0)
