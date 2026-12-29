# SPDX-License-Identifier: GPL-2.0-or-later
"""What a program asks Windows for and Wine does not have (N-927p). The programs and the Wine here are made up."""
import json
import struct
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import asks  # noqa: E402


def program(bits, wants, late=()):
    """The bytes of a program that asks for WANTS: {library: [name or number]}."""
    wide = bits == 64
    optional, thunk, base = (240 if wide else 224), (8 if wide else 4), 0x1000
    data = bytearray(20 * (len(wants) + 1) + 32 * (len(late) + 1))

    def put(raw):
        at = len(data)
        data.extend(raw)
        return base + at

    for entries, start, size, name_at, thunk_at in ((wants, 0, 20, 12, 0), (dict(late), 20 * (len(wants) + 1), 32, 4, 16)):
        for i, (library, functions) in enumerate(entries.items()):
            words = [(1 << (bits - 1)) | f if isinstance(f, int) else put(b"\0\0" + f.encode() + b"\0") for f in functions] + [0]
            table = put(b"".join(w.to_bytes(thunk, "little") for w in words))
            struct.pack_into("<I", data, start + size * i + name_at, put(library.encode() + b"\0"))
            struct.pack_into("<I", data, start + size * i + thunk_at, table)
    out = bytearray(0x400)
    out[:2] = b"MZ"
    struct.pack_into("<I", out, 0x3C, 0x80)
    out[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HH", out, 0x84, 0x8664 if wide else 0x14C, 1)
    struct.pack_into("<H", out, 0x80 + 20, optional)
    struct.pack_into("<H", out, 0x98, 0x20B if wide else 0x10B)
    directories = 0x98 + (112 if wide else 96)
    struct.pack_into("<II", out, directories + 8, base, 1)
    if late:
        struct.pack_into("<II", out, directories + 8 * 13, base + 20 * (len(wants) + 1), 1)
    struct.pack_into("<8sIIII", out, 0x98 + optional, b".rdata", len(data), base, len(data), 0x400)
    return bytes(out + data)


@pytest.fixture
def wine(tmp_path):
    for library, spec in {
        "kernel32": "@ stdcall Known(long)\n@ stub Empty\n@ stdcall -arch=i386 Only32()\n@ stdcall -arch=win64 Only64()\n",
        "d2d1": "3 stdcall D2D1CreateFactory(long)\n7 stub -noname SevenIsEmpty\n",
        "shared": "@ stdcall Elsewhere()\n",
    }.items():
        (tmp_path / "wine/dlls" / library).mkdir(parents=True)
        (tmp_path / "wine/dlls" / library / f"{library}.spec").write_text(spec)
    return tmp_path / "wine"


def look(tmp_path, wine, files):
    folder = tmp_path / "program"
    folder.mkdir(exist_ok=True)
    for name, data in files.items():
        (folder / name).write_bytes(data)
    return asks.look(folder, wine)


def test_what_is_there_is_no_gap_and_what_is_not_is(tmp_path, wine):
    found = look(tmp_path, wine, {"a.exe": program(64, {"KERNEL32.dll": ["Known", "Empty", "Nowhere"], "d2d1.dll": [3, 7, 1]})})
    assert found["requests"] == 6
    assert {(g["library"], g["function"], g["what"]) for g in found["gaps"]} == {
        ("kernel32.dll", "Empty", "stub"), ("kernel32.dll", "Nowhere", "missing"), ("d2d1.dll", "#7 SevenIsEmpty", "stub"), ("d2d1.dll", "#1", "missing"),
    }


@pytest.mark.parametrize("bits, gap", [(32, "Only64"), (64, "Only32")])
def test_a_function_only_the_other_kind_of_program_has_is_a_gap(tmp_path, wine, bits, gap):
    found = look(tmp_path, wine, {"a.exe": program(bits, {"kernel32.dll": ["Only32", "Only64"]})})
    assert [g["function"] for g in found["gaps"]] == [gap]


def test_a_library_of_the_program_itself_is_no_gap_and_an_unknown_one_is_told(tmp_path, wine):
    found = look(tmp_path, wine, {"a.exe": program(64, {"own.dll": ["X"], "strange.dll": ["Y"]}), "own.dll": program(64, {"kernel32.dll": ["Known"]})})
    assert found["gaps"] == [] and found["unknown_libraries"] == ["strange.dll"]


def test_an_api_set_is_looked_for_in_every_library(tmp_path, wine):
    found = look(tmp_path, wine, {"a.exe": program(64, {"api-ms-win-core-x-l1-1-0.dll": ["Elsewhere", "Nowhere"]})})
    assert [g["function"] for g in found["gaps"]] == ["Nowhere"]


def test_what_is_only_loaded_when_it_is_used_is_marked(tmp_path, wine):
    found = look(tmp_path, wine, {"a.exe": program(64, {"kernel32.dll": ["Known"]}, late={"kernel32.dll": ["Nowhere"]})})
    assert found["gaps"][0]["late"] is True


def test_what_is_no_program_or_is_cut_off_is_said_and_not_the_end(tmp_path, wine):
    whole = program(64, {"kernel32.dll": ["Nowhere"]})
    found = look(tmp_path, wine, {"a.exe": whole, "b.exe": b"MZ" + b"\0" * 9, "c.dll": whole[:0x410], "d.dll": b""})
    assert len(found["gaps"]) == 1 and sorted(found["not_read"]) == ["b.exe", "c.dll", "d.dll"]


def test_the_table_has_the_gap_most_programs_wait_for_first(tmp_path):
    gap = lambda f: {"library": "x.dll", "function": f, "what": "missing", "late": False, "wanted_by": ["a.exe"]}  # noqa: E731
    for name, functions in {"one": ["A", "B"], "two": ["B"], "three": ["B", "C", "A"]}.items():
        (tmp_path / f"{name}.json").write_text(json.dumps({"requests": 5, "programs": 1, "gaps": [gap(f) for f in functions], "not_read": [], "unknown_libraries": []}))
    table = asks.table(sorted(tmp_path.glob("*.json")), at_least=2)
    assert [(row["function"], row["programs"]) for row in table] == [("B", ["one", "three", "two"]), ("A", ["one", "three"])]
