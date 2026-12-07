# SPDX-License-Identifier: GPL-2.0-or-later
"""N-416: every graphic nisse inherits is either replaced (a nisse package ships it) or explicitly accepted.

tools/brandart/accepted.toml lists what Bert accepted (2026-12-07): whole KDE sets, by inventory group and owning package.
tools/brandart/accepted.py checks an inventory.json against it; extract_in_vm.sh runs that check after each re-extraction."""
import json
import subprocess
import sys
import tomllib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import accepted  # noqa: E402

ACCEPTED = HERE.parent / "accepted.toml"


def inv(*items):
    groups = {}
    for gid, iid, owner, kind in items:
        groups.setdefault(gid, []).append({"id": f"{gid}/{iid}", "owner": owner, "kind": kind, "source": f"/usr/share/{iid}"})
    return {"groups": [{"id": g, "items": its} for g, its in groups.items()]}


SETS = [{"group": "icons", "package": "breeze-icon-theme", "why": "KDE set"}]


def test_a_nisse_owned_graphic_counts_as_replaced():
    assert accepted.unaccepted(inv(("logos", "a", "nisse-branding-0.2-7.fc44", "image")), SETS) == []


def test_a_graphic_of_an_accepted_set_passes():
    assert accepted.unaccepted(inv(("icons", "a", "breeze-icon-theme-6.25.0-1.fc44", "icon")), SETS) == []


def test_an_inherited_graphic_outside_the_accepted_sets_fails():
    got = accepted.unaccepted(inv(("wallpapers", "flow", "plasma-workspace-wallpapers-6.6.4-1.fc44", "image")), SETS)
    assert [g["id"] for g in got] == ["wallpapers/flow"]


def test_a_set_is_accepted_only_in_its_own_group():
    got = accepted.unaccepted(inv(("logos", "x", "breeze-icon-theme-6.25.0-1.fc44", "image")), SETS)
    assert [g["id"] for g in got] == ["logos/x"]


def test_a_graphic_of_unknown_origin_fails():
    got = accepted.unaccepted(inv(("boot", "x", "", "image")), SETS)
    assert [g["id"] for g in got] == ["boot/x"]


def test_a_graphic_bert_kept_by_name_passes():
    got = accepted.unaccepted(inv(("boot", "spinner", "plymouth-theme-spinner-24.004.60-1.fc44", "image")), SETS, keep=["boot/spinner"])
    assert got == []


def test_every_kept_id_in_the_list_has_a_reason():
    keeps = tomllib.loads(ACCEPTED.read_text(encoding="ascii")).get("keep", [])
    assert all(k["id"] and k["why"] for k in keeps)
    assert "boot/spinner" in [k["id"] for k in keeps]


def test_art_requests_are_not_inherited_graphics():
    # requests are N-415's (test_art_ownership.py): each has an owner task or a shipped path
    assert accepted.unaccepted(inv(("boot", "request-x", "", "missing")), SETS) == []


def test_the_package_name_is_matched_whole_not_as_a_prefix():
    got = accepted.unaccepted(inv(("icons", "a", "breeze-icon-theme-extra-1.0-1.fc44", "icon")), SETS)
    assert [g["id"] for g in got] == ["icons/a"]


def test_the_accepted_list_is_well_formed_and_leaves_kde_wallpapers_out():
    sets = tomllib.loads(ACCEPTED.read_text(encoding="ascii"))["set"]
    assert sets and all(s["group"] and s["package"] and s["why"] for s in sets)
    # Bert, 2026-12-07: KDE's wallpaper collection is dropped from the image, not accepted
    assert not any(s["package"] == "plasma-workspace-wallpapers" for s in sets)
    assert any(s["package"] == "plasma-lookandfeel-fedora" for s in sets)  # Bert, 2026-12-07: keep and accept


def test_the_command_lists_what_is_unaccepted_and_exits_1(tmp_path):
    p = tmp_path / "inventory.json"
    p.write_text(json.dumps(inv(("wallpapers", "flow", "plasma-workspace-wallpapers-6.6.4-1.fc44", "image"))))
    r = subprocess.run([sys.executable, str(HERE.parent / "accepted.py"), str(p)], capture_output=True, text=True)
    assert r.returncode == 1
    assert "wallpapers/flow" in r.stdout and "plasma-workspace-wallpapers" in r.stdout


def test_the_command_exits_0_when_everything_is_replaced_or_accepted(tmp_path):
    p = tmp_path / "inventory.json"
    p.write_text(json.dumps(inv(("logos", "a", "nisse-branding-0.2-7.fc44", "image"))))
    r = subprocess.run([sys.executable, str(HERE.parent / "accepted.py"), str(p)], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr


def test_each_re_extraction_runs_the_check():
    text = (HERE.parent / "extract_in_vm.sh").read_text(encoding="ascii")
    assert "tools/brandart/accepted.py out/brandart/inventory.json" in text.splitlines()[-1]
