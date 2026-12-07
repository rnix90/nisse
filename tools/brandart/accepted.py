# SPDX-License-Identifier: GPL-2.0-or-later
"""N-416: list the inherited graphics of an inventory.json that are neither replaced nor accepted.

A graphic is replaced when a nisse package owns it, and accepted when its group and owning package are a set in accepted.toml or
Bert kept it by name there (a "keep" verdict on the brand art page).
Art requests (kind "missing") are not graphics in the image; test_art_ownership.py holds them to an owner.
  python tools/brandart/accepted.py out/brandart/inventory.json      exit 1 and a list when anything is left"""
import json
import re
import sys
import tomllib
from pathlib import Path

ACCEPTED = Path(__file__).resolve().parent / "accepted.toml"


def package_name(nvr):
    """breeze-icon-theme-6.25.0-1.fc44 -> breeze-icon-theme (name-version-release)."""
    m = re.match(r"^(.+)-[^-]+-[^-]+$", nvr or "")
    return m.group(1) if m else ""


def load(path=ACCEPTED):
    """(sets, kept ids) of accepted.toml."""
    data = tomllib.loads(Path(path).read_text(encoding="ascii"))
    return data["set"], [k["id"] for k in data.get("keep", [])]


def unaccepted(inventory, sets, keep=()):
    ok = {(s["group"], s["package"]) for s in sets}
    left = []
    for group in inventory["groups"]:
        for item in group["items"]:
            if item.get("kind") == "missing" or item["id"] in keep:
                continue
            name = package_name(item.get("owner"))
            if name.startswith("nisse-") or (group["id"], name) in ok:
                continue
            left.append({"id": item["id"], "package": name or "(unknown)", "source": item.get("source") or ""})
    return left


def main(argv):
    inventory = json.loads(Path(argv[1]).read_text(encoding="utf-8"))
    sets, keep = load()
    left = unaccepted(inventory, sets, keep)
    for g in left:
        print(f"not replaced or accepted: {g['id']}  ({g['package']})  {g['source']}")
    print(f"{len(left)} inherited graphics are neither replaced nor accepted" if left
          else "every inherited graphic is replaced or accepted")
    return 1 if left else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
