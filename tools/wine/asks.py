#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Which functions the programs of a package or a folder ask Windows for that Wine does not have, or has only as a stub (N-927m, N-927p).

    python tools/wine/asks.py PACKAGE.msix|FOLDER WINE-SOURCE [--json FILE]     one program: what is missing
    python tools/wine/asks.py table FILE.json... [--at-least 2]                 several: what is missing for most of them first

It reads import tables only, as the loader does, of 32-bit and 64-bit programs. Not seen this way: what .NET code calls, Windows Runtime classes, and whether a function does the right thing.
"""
import argparse
import collections
import json
import os
import re
import struct
import sys
import zipfile
from pathlib import Path

LINE = re.compile(r"\s*(@|\d+)\s+(stdcall|cdecl|stub|varargs|extern|thiscall|fastcall|equate|pascal)\s+((?:-\S+\s+)*)([^\s(]+)")
OWN_ENDING = ("drv", "exe", "sys", "acm", "cpl", "ocx")
NAMES = {64: ("x86_64", "win64"), 32: ("i386", "win32")}


class Wine:
    """What the libraries of a Wine source tree export to programs of BITS bits."""

    def __init__(self, source, bits):
        self.names, self.numbers = collections.defaultdict(dict), collections.defaultdict(dict)
        for folder in sorted((Path(source) / "dlls").iterdir()):
            spec = next((s for s in (folder / f"{folder.name}.spec", folder / f"{folder.stem}.spec") if s.is_file()), None)
            if not spec:
                continue
            library = (folder.name if folder.suffix[1:] in OWN_ENDING else folder.name + ".dll").lower()
            self.names[library]             # there, even if it exports nothing
            for line in spec.read_text(encoding="latin-1").splitlines():
                m = LINE.match(line.split("#")[0])
                if not m:
                    continue
                number, kind, flags, name = m.groups()
                arch = re.search(r"-arch=(\S+)", flags)
                if arch and not self._for(arch[1].split(","), bits):
                    continue
                state = "stub" if kind == "stub" else "ok"
                if "-noname" not in flags:
                    self.names[library][name] = state
                if number != "@":
                    self.numbers[library][int(number)] = (state, name)
        self.anywhere = {f for functions in self.names.values() for f, state in functions.items() if state == "ok"}

    @staticmethod
    def _for(arches, bits):
        return any(a[1:] not in NAMES[bits] if a[0] == "!" else a in NAMES[bits] for a in arches)

    def gap(self, library, function):
        """(how it is called in the table, 'missing' or 'stub'), None when Wine has it, 'unknown' for a library it does not know."""
        if library.startswith(("api-ms-", "ext-ms-")):      # a name for a part of Windows, whichever library that is in
            return None if isinstance(function, int) or function in self.anywhere else (function, "missing")
        if library not in self.names:
            return "unknown"
        if isinstance(function, int):
            state, name = self.numbers[library].get(function, ("missing", ""))
            return None if state == "ok" else (f"#{function} {name}".strip(), state)
        state = self.names[library].get(function, "missing")
        return None if state == "ok" else (function, state)


def imports(b):
    """(bits, [(late, library, name or number)]) of a program; None when it is for another kind of computer."""
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    if b[:2] != b"MZ" or b[pe:pe + 4] != b"PE\0\0":
        raise ValueError("no program")
    machine, count = struct.unpack_from("<HH", b, pe + 4)
    if machine not in (0x8664, 0x14C):
        return None
    size, start = struct.unpack_from("<H", b, pe + 20)[0], pe + 24
    wide = struct.unpack_from("<H", b, start)[0] == 0x20B
    sections = [struct.unpack_from("<8sIIII", b, start + size + 40 * i) for i in range(count)]
    word, step, by_number = ("<Q", 8, 1 << 63) if wide else ("<I", 4, 1 << 31)
    image = struct.unpack_from("<Q", b, start + 24)[0] if wide else struct.unpack_from("<I", b, start + 28)[0]

    def offset(rva):
        for _, virtual, at, raw, where in sections:
            if at <= rva < at + max(virtual, raw):
                return where + rva - at
        raise ValueError("an address outside")

    def text(rva):
        at = offset(rva)
        return b[at:b.index(0, at)].decode("latin-1")

    out = []
    for late, directory, entry, name_at, table_at in ((False, 1, 20, 12, 0), (True, 13, 32, 4, 16)):
        rva = struct.unpack_from("<I", b, start + (112 if wide else 96) + 8 * directory)[0]
        if not rva:
            continue
        p = offset(rva)
        while True:
            name, table, bound = (struct.unpack_from("<I", b, p + at)[0] for at in (name_at, table_at, 16))
            if not name:
                break
            # an old way of loading late has addresses where the others have distances
            old = late and not struct.unpack_from("<I", b, p)[0] & 1 and not wide and name >= image
            less = image if old else 0
            library, q = text(name - less).lower(), offset((table or bound) - less)
            while value := struct.unpack_from(word, b, q)[0]:
                out.append((late, library, value & 0xFFFF if value & by_number else text((value & (by_number - 1)) - less + 2)))
                q += step
            p += entry
    return (64 if wide else 32), out


def programs(source):
    """(name, bytes) of every program and library in a folder or a package."""
    ending = (".exe", ".dll", ".node")
    if os.path.isdir(source):
        for folder, _, names in os.walk(source):
            for name in sorted(names):
                if name.lower().endswith(ending):
                    yield os.path.relpath(os.path.join(folder, name), source).replace("\\", "/"), Path(folder, name).read_bytes()
    else:
        with zipfile.ZipFile(source) as z:
            for i in z.infolist():
                if i.filename.lower().endswith(ending):
                    yield i.filename, z.read(i)


def look(source, wine):
    asked, not_read, own, count = [], [], set(), 0
    for name, data in programs(source):
        count += 1
        own.add(os.path.basename(name).lower())
        try:
            found = imports(data)
        except (ValueError, struct.error, IndexError):
            not_read.append(name)
            continue
        if found:
            asked.append((name, *found))
    have, gaps, unknown, requests = {}, {}, set(), 0
    for name, bits, wanted in asked:
        have.setdefault(bits, None)
        have[bits] = have[bits] or Wine(wine, bits)
        for late, library, function in wanted:
            if library in own:
                continue
            requests += 1
            gap = have[bits].gap(library, function)
            if gap == "unknown":
                unknown.add(library)
            elif gap:
                g = gaps.setdefault((library, *gap), {"library": library, "function": gap[0], "what": gap[1], "late": True, "wanted_by": []})
                g["late"] = g["late"] and late
                if os.path.basename(name) not in g["wanted_by"]:
                    g["wanted_by"].append(os.path.basename(name))
    return {"programs": count, "requests": requests, "gaps": [gaps[k] for k in sorted(gaps)], "unknown_libraries": sorted(unknown), "not_read": not_read}


def table(files, at_least=1):
    """The gaps of several looks, the one most programs wait for first."""
    waiting = collections.defaultdict(set)
    for file in files:
        for g in json.loads(Path(file).read_text(encoding="utf-8"))["gaps"]:
            waiting[g["library"], g["function"], g["what"]].add(Path(file).stem)
    rows = [{"library": k[0], "function": k[1], "what": k[2], "programs": sorted(v)} for k, v in waiting.items() if len(v) >= at_least]
    return sorted(rows, key=lambda r: (-len(r["programs"]), r["library"], r["function"]))


def main(argv):
    if argv[:1] == ["table"]:
        ap = argparse.ArgumentParser(prog="asks.py table")
        ap.add_argument("files", nargs="+")
        ap.add_argument("--at-least", type=int, default=1)
        args = ap.parse_args(argv[1:])
        for r in table(args.files, args.at_least):
            print(f"{len(r['programs'])}  {r['what']:8} {r['library']:40} {r['function']:56} {', '.join(r['programs'])}")
        return
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("source")
    ap.add_argument("wine")
    ap.add_argument("--json")
    args = ap.parse_args(argv)
    found = look(args.source, args.wine)
    if args.json:
        Path(args.json).write_text(json.dumps(found, indent=1), encoding="utf-8")
    print(f"{found['programs']} programs and libraries, {found['requests']} requests, {len(found['gaps'])} missing")
    for name in found["not_read"]:
        print("not read:", name)
    for name in found["unknown_libraries"]:
        print("no library:", name)
    for g in found["gaps"]:
        print(f"{g['what']:8} {'late' if g['late'] else '    '} {g['library']:40} {g['function']:56} {', '.join(g['wanted_by'][:4])}")


if __name__ == "__main__":
    main(sys.argv[1:])
