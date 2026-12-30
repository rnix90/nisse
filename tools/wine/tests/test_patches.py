# SPDX-License-Identifier: GPL-2.0-or-later
"""N-927k: every patch in nisse's own Wine says where it came from and why it is there (docs/superpowers/specs/2026-12-27-nisse-wine-design.md)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import patches  # noqa: E402

GOOD = {
    "file": "0001-a.patch",
    "origin": "nisse",
    "author": "nisse",
    "license": "LGPL-2.1-or-later",
    "why": "Outlook crashed when two threads checked a certificate at once.",
    "needed_by": "Outlook (classic)",
    "test": "dlls/crypt32/tests/chain.c",
    "engines": ["wine"],
    "reviewed": "2026-12-27",
}


def folder(tmp_path, files=("0001-a.patch",), entries=(GOOD,), body="--- a/x\n+++ b/x\n@@ -1 +1 @@\n-a\n+b\n"):
    for name in files:
        (tmp_path / name).write_text(body)
    text = ""
    for e in entries:
        text += "[[patch]]\n" + "".join(f"{k} = {v!r}\n".replace("'", '"') for k, v in e.items()) + "\n"
    (tmp_path / "SOURCES.toml").write_text(text)
    return tmp_path


def test_a_good_folder_has_no_problems(tmp_path):
    assert patches.problems(folder(tmp_path)) == []


def test_a_patch_without_an_entry_is_a_problem(tmp_path):
    assert patches.problems(folder(tmp_path, entries=())) == ["0001-a.patch has no entry in SOURCES.toml"]


def test_an_entry_without_its_patch_or_twice_is_a_problem(tmp_path):
    assert patches.problems(folder(tmp_path, files=())) == ["0001-a.patch is in SOURCES.toml and not in the folder"]
    assert "0001-a.patch is in SOURCES.toml twice" in patches.problems(folder(tmp_path, entries=(GOOD, GOOD)))


def test_every_field_is_needed_and_not_empty(tmp_path):
    for field in GOOD:
        if field == "file":
            continue
        assert patches.problems(folder(tmp_path, entries=({k: v for k, v in GOOD.items() if k != field},))) == [f"0001-a.patch: {field} is missing"]
        assert patches.problems(folder(tmp_path, entries=({**GOOD, field: [] if field == "engines" else ""},))) == [f"0001-a.patch: {field} is missing"]


def test_a_patch_from_another_project_names_its_commit(tmp_path):
    ok = {**GOOD, "origin": "https://github.com/TitoTFP/o365-wine a6d9b78f9b9f306b3a409e033a5f5620b678c9c2 patches/0007.patch"}
    assert patches.problems(folder(tmp_path, entries=(ok,))) == []
    assert patches.problems(folder(tmp_path, entries=({**GOOD, "origin": "o365-wine"},))) == ["0001-a.patch: origin is not 'nisse' or 'ADDRESS COMMIT PATH'"]


def test_only_a_license_wine_can_take(tmp_path):
    assert patches.problems(folder(tmp_path, entries=({**GOOD, "license": "MIT"},))) == []
    assert patches.problems(folder(tmp_path, entries=({**GOOD, "license": "GPL-2.0-or-later"},))) == ["0001-a.patch: GPL-2.0-or-later cannot go into Wine"]


def test_an_engine_that_does_not_exist(tmp_path):
    assert patches.problems(folder(tmp_path, entries=({**GOOD, "engines": ["wine", "crossover"]},))) == ["0001-a.patch: there is no engine 'crossover'"]


def test_words_that_show_a_look_inside_a_microsoft_file(tmp_path):
    for line in ("The native runtime has it at RVA 0xf270.", "Found by disassembling combase.", "whose first instruction is a call", "symbols from mspst32.pdb", "MSPST32.DLL+0xfde"):
        found = patches.problems(folder(tmp_path, body=f"Why.\n{line}\n---\n--- a/x\n+++ b/x\n"))
        assert found == ["0001-a.patch: line 2 reads like a look inside a Microsoft file"], line


def test_an_engine_gets_its_patches_in_the_order_of_their_names(tmp_path):
    both, wine = {**GOOD, "file": "0002-b.patch", "engines": ["wine", "proton"]}, GOOD
    f = folder(tmp_path, files=("0002-b.patch", "0001-a.patch"), entries=(both, wine))
    assert patches.listed(f, "wine") == ["0001-a.patch", "0002-b.patch"]
    assert patches.listed(f, "proton") == ["0002-b.patch"]


def test_a_folder_with_a_problem_lists_nothing(tmp_path):
    import pytest
    with pytest.raises(SystemExit):
        patches.main(["list", "wine", str(folder(tmp_path, entries=()))])


def test_the_folder_as_it_is_has_no_problems():
    assert patches.problems(patches.FOLDER) == []


def test_a_probe_that_is_named_must_be_there(tmp_path):
    here = tmp_path / "patches"
    here.mkdir()
    entry = dict(GOOD, test="probes/vdisk.c")
    assert patches.problems(folder(here, entries=(entry,))) == ["0001-a.patch: its test probes/vdisk.c is not in the repo"]
    (tmp_path / "probes").mkdir()
    (tmp_path / "probes" / "vdisk.c").write_text("int main(void) { return 0; }\n")
    assert patches.problems(here) == []
