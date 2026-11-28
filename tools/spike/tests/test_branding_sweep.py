# SPDX-License-Identifier: GPL-2.0-or-later
"""N-516c: the branding sweep finds the places that name KDE, Plasma or Fedora and suggests a verdict."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import branding_sweep as bs  # noqa: E402


def make_root(tmp_path):
    (tmp_path / "usr/share/applications").mkdir(parents=True)
    (tmp_path / "usr/lib").mkdir(parents=True)
    (tmp_path / "usr/share/metainfo").mkdir(parents=True)
    (tmp_path / "etc/xdg").mkdir(parents=True)
    (tmp_path / "usr/lib/os-release").write_text('NAME="nisse"\nPRETTY_NAME="nisse 1"\nANSI_COLOR="0;38;2;60;110;180"\nHOME_URL="https://fedoraproject.org/"\n', encoding="utf-8")

    def desktop(name, body):
        (tmp_path / "usr/share/applications" / name).write_text("[Desktop Entry]\nType=Application\n" + body, encoding="utf-8")

    desktop("a.desktop", "Name=KDE Connect\nComment=Connect your phone.\n")
    desktop("b.desktop", "Name=Fedora Media Writer\nComment=Write images to a USB stick.\n")
    desktop("c.desktop", "Name=About This System\nComment=Based on Fedora Linux and KDE Plasma.\n")
    desktop("d.desktop", "Name=Hidden Thing\nNoDisplay=true\nComment=KDE secret\n")
    desktop("e.desktop", "Name=Plain\nComment=Nothing to see.\n")
    (tmp_path / "usr/share/metainfo/x.metainfo.xml").write_text("<component><name>Fedora Welcome</name><summary>Hello</summary></component>", encoding="utf-8")
    return tmp_path


def test_the_places_that_name_a_product_are_found_and_the_rest_are_not(tmp_path):
    rows = bs.sweep(make_root(tmp_path))
    where = {r[0] for r in rows}
    assert "menu entry a.desktop" in where and "menu entry b.desktop" in where and "menu entry c.desktop" in where
    assert "menu entry e.desktop" not in where, "a plain entry is not a hit"
    assert "menu entry d.desktop" not in where, "a NoDisplay entry is not user-visible"
    assert any(r[0].startswith("identity file /usr/lib/os-release") and "fedoraproject" in r[2] for r in rows)
    assert any(r[0].startswith("appstream") and "Fedora Welcome" in r[2] for r in rows)


def test_verdicts():
    assert bs.verdict("KDE Connect", "menu entry a.desktop") == "keep"
    assert bs.verdict("Fedora Media Writer", "menu entry b.desktop") == "change"
    assert bs.verdict("Based on Fedora Linux and KDE Plasma.", "menu entry c.desktop") == "credit"
    assert bs.verdict("Fedora", "identity file /usr/share/licenses/x") == "credit"
    assert bs.verdict("Konsole", "menu entry k.desktop") == "keep"


def test_the_report_is_markdown_with_totals_and_every_row(tmp_path):
    text = bs.render(bs.sweep(make_root(tmp_path)))
    assert text.startswith("# Branding sweep report (N-516c)")
    assert "Totals:" in text and "| menu entry b.desktop | Name | Fedora Media Writer |" in text
    assert all(ord(c) < 128 for c in text)
