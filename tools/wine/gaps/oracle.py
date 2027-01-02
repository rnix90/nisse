# SPDX-License-Identifier: GPL-2.0-or-later
"""Ask Windows: run small test programs in Windows Sandbox, never on the computer itself.

  python oracle.py start            open the Sandbox (one window) and wait for it
  python oracle.py stop             tell the loop inside to end

The Sandbox has no network, no clipboard and one shared folder that holds only the jobs."""
import os, shutil, subprocess, sys, time

SHARE = os.environ.get("GAP_SHARE", r"D:\nisse-build-vm\gap\sbx\jobs")
HERE = os.path.dirname(os.path.abspath(__file__))
QUIET = 45  # seconds without a beat from the loop inside, after which the Sandbox counts as dead


def config(share):
    return f"""<Configuration>
<Networking>Disable</Networking><VGpu>Disable</VGpu><ClipboardRedirection>Disable</ClipboardRedirection>
<AudioInput>Disable</AudioInput><VideoInput>Disable</VideoInput><PrinterRedirection>Disable</PrinterRedirection><MemoryInMB>4096</MemoryInMB>
<MappedFolders><MappedFolder><HostFolder>{share}</HostFolder><SandboxFolder>C:\\gap</SandboxFolder><ReadOnly>false</ReadOnly></MappedFolder></MappedFolders>
<LogonCommand><Command>powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\\gap\\sandbox_loop.ps1</Command></LogonCommand>
</Configuration>
"""


def start(wait=180):
    os.makedirs(SHARE, exist_ok=True)
    for f in ("alive.txt", "stop.txt", "beat.txt"):
        if os.path.exists(os.path.join(SHARE, f)):
            os.remove(os.path.join(SHARE, f))
    shutil.copy(os.path.join(HERE, "sandbox_loop.ps1"), SHARE)
    wsb = os.path.join(os.path.dirname(SHARE), "gap.wsb")
    with open(wsb, "w", newline="\r\n") as f:
        f.write(config(SHARE))
    info = subprocess.STARTUPINFO(); info.dwFlags = subprocess.STARTF_USESHOWWINDOW; info.wShowWindow = 7  # minimized, without the focus
    subprocess.Popen([r"C:\Windows\System32\WindowsSandbox.exe", wsb], startupinfo=info)
    for _ in range(wait):
        if os.path.exists(os.path.join(SHARE, "alive.txt")):
            return True
        time.sleep(1)
    return False


def beat():
    try:
        with open(os.path.join(SHARE, "beat.txt")) as f: return f.read().strip()
    except OSError: return ""


def gone():
    """No Sandbox is there at all (one that is there but does not answer is left to a person)."""
    return "vmmemWindowsSandbox" not in subprocess.run(["tasklist", "/fo", "csv", "/nh"], capture_output=True, text=True, errors="replace").stdout


def revive():
    """Start a dead Sandbox again. Many workers may see it at once; one starts it, the others wait for its beat."""
    lock = os.path.join(SHARE, "start.lock")
    try: os.close(os.open(lock, os.O_CREAT | os.O_EXCL))
    except FileExistsError:
        if time.time() - os.path.getmtime(lock) > 300: os.remove(lock)
        return False
    try:
        was = beat(); time.sleep(min(3, QUIET))
        if beat() != was: return True
        if not gone(): return False
        print("the Sandbox was gone; it is started again", file=sys.stderr); return start()
    finally: os.remove(lock)


def run(jobs, limit=150):
    """jobs: name -> bytes of a program. Returns name -> (exit code as text, output); a program that gave no answer is missing."""
    todo, got = {}, {}; last, seen, again = beat(), time.time(), False
    for name, data in jobs.items():
        n = f"{name}-{os.getpid()}-{time.time_ns() % 10**9}"
        with open(os.path.join(SHARE, n + ".exe"), "wb") as f:
            f.write(data)
        open(os.path.join(SHARE, n + ".go"), "w").close()
        todo[n] = name
    end = time.time() + limit
    while todo and time.time() < end:
        for n in list(todo):
            b = os.path.join(SHARE, n)
            if os.path.exists(b + ".done"):
                time.sleep(0.1)
                with open(b + ".done") as f:
                    code = f.read().strip()
                out = b""
                if os.path.exists(b + ".out"):
                    with open(b + ".out", "rb") as f:
                        out = f.read().replace(b"\r\n", b"\n").rstrip(b"\x1a")
                got[todo.pop(n)] = (code, out); clean(n)
        now, quiet = beat(), time.time() - seen > QUIET
        back = now != last or (quiet and not again and revive())  # started again by another worker, or by this one
        if back: last, seen = beat(), time.time()
        if back and quiet and not again:
            again = True; end = time.time() + limit
            for n in todo: open(os.path.join(SHARE, n + ".go"), "w").close()  # one more try: a program that ends Windows gets no third
        time.sleep(0.2)
    for n in todo:
        clean(n)
    return got


def clean(n):
    for e in (".exe", ".go", ".out", ".done"):
        try: os.remove(os.path.join(SHARE, n + e))
        except OSError: pass


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["start"]: sys.exit(0 if start() else 1)
    if a[:1] == ["stop"]: open(os.path.join(SHARE, "stop.txt"), "w").close(); sys.exit(0)
    sys.exit(__doc__)
