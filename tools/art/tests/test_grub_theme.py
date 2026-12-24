# SPDX-License-Identifier: GPL-2.0-or-later
"""N-502: the committed GRUB theme folder that the nisse-grub-theme package installs. The pictures and theme.txt come from
tools/art/grub_theme.py (the same Ember pieces as the approved boot mock, N-412); the static Nunito fonts sit next to them and are
turned into GRUB's .pf2 format when the package is built. These tests keep the folder whole, palette-only and honest to the mock
(redrawn in N-502 for what GRUB can do, and in N-502b to fit every screen size: a countdown line and bar; rows centered by padded titles, N-502c).

Facts about GRUB the tests rely on, all verified in the N-502 spike (GRUB 2.12, BIOS and UEFI):
  * GRUB draws the first-listed component of theme.txt on top, so the countdown bar is listed before the picture of its track;
  * a progress bar is at least 28 px high, and its fill sits inside the border of its (invisible) frame pieces;
  * menu rows cannot be centered, and the selected row is drawn from nine pieces (a rounded Ember box);
  * the countdown text takes one number (%d), so the unit is the short "s", which reads right for one second as for ten."""
import json
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import grub_theme  # noqa: E402
import boot_mocks  # noqa: E402

ROOT = HERE.parents[2]
THEME = ROOT / "assets" / "art" / "grub" / "nisse"
PALETTE = json.loads((ROOT / "assets" / "palette" / "ember.json").read_text(encoding="ascii"))
CAPITAL = "N" + "isse"
NINE = ("nw", "n", "ne", "w", "c", "e", "sw", "s", "se")


def rgb(hexstr):
    h = hexstr.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def palette_rgbs():
    return {rgb(e["hex"]) for g in ("dark", "light") for e in PALETTE[g].values()}


def theme_text():
    return (THEME / "theme.txt").read_text(encoding="ascii")


def components(text):
    """[(kind, {property: value})] in file order, for the '+ kind { ... }' blocks of theme.txt."""
    out = []
    for m in re.finditer(r"^\+ (\w+) \{(.*?)^\}", text, re.S | re.M):
        props = {}
        for line in m.group(2).splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                props[k.strip()] = v.strip().strip('"')
        out.append((m.group(1), props))
    return out


def test_the_theme_folder_is_whole_and_has_nothing_extra():
    have = sorted(p.name for p in THEME.iterdir())
    assert have == sorted(grub_theme.theme_files()), set(have) ^ set(grub_theme.theme_files())


def test_every_picture_theme_txt_names_exists_and_a_pattern_has_all_nine_pieces():
    text = theme_text()
    for name in re.findall(r'"([\w*.-]+\.png)"', text):
        if "*" in name:
            for piece in NINE:
                assert (THEME / name.replace("*", piece)).is_file(), name.replace("*", piece)
        else:
            assert (THEME / name).is_file(), name


def test_the_pictures_use_palette_colors_only():
    """Flat shapes in palette colors; only the smoothed edges (a blend of two palette colors) are in between. The most common solid
    colors of every picture are palette colors, and the track has both of its own: the surface fill and the outline edge."""
    allowed = palette_rgbs()
    for p in sorted(THEME.glob("*.png")):
        a = np.asarray(Image.open(p).convert("RGBA")).reshape(-1, 4)
        solid = a[a[:, 3] == 255][:, :3]
        if not len(solid):
            continue
        colors, counts = np.unique(solid, axis=0, return_counts=True)
        top = [tuple(int(x) for x in colors[i]) for i in np.argsort(-counts)[:2]]
        assert top[0] in allowed, f"{p.name}: its main color {top[0]} is not a palette color"
        if p.name != "bartrack.png":
            inside = sum(1 for px in map(tuple, solid.tolist()) if px in allowed)
            floor = 0.80 if p.name == "logo.png" else 0.85     # N-901h: at 140 px wide the stacked logo has proportionally more smoothed edge pixels than at 200
            assert inside / len(solid) >= floor, f"{p.name}: only {inside} of {len(solid)} solid pixels are palette colors"
    track = np.asarray(Image.open(THEME / "bartrack.png").convert("RGBA"))
    assert tuple(int(x) for x in track[grub_theme.BAR_H // 2, grub_theme.BAR_W // 2, :3]) == rgb(PALETTE["dark"]["surface"]["hex"])       # the middle of the track
    assert tuple(int(x) for x in track[0, grub_theme.BAR_W // 2, :3]) == rgb(PALETTE["dark"]["outline"]["hex"])        # its top edge


def test_the_screen_colors_are_the_palette_ones():
    text = theme_text()
    d = lambda n: PALETTE["dark"][n]["hex"].lower()  # noqa: E731
    assert f'desktop-color: "{d("base")}"' in text
    props = dict(components(text)[[k for k, _ in components(text)].index("boot_menu")][1])
    assert props["item_color"].lower() == d("text")
    assert props["selected_item_color"].lower() == d("on-accent")      # Ink on Ember, never Paper (3.1 to 1)
    labels = [p for k, p in components(text) if k == "label"]
    assert labels and all(p["color"].lower() == d("text-muted") for p in labels)


def test_the_selected_row_is_a_rounded_ember_box_of_nine_pieces():
    acc = rgb(PALETTE["dark"]["accent"]["hex"])
    for piece in NINE:
        a = np.asarray(Image.open(THEME / f"select_{piece}.png").convert("RGBA"))
        solid = a[a[:, :, 3] == 255][:, :3]
        assert all(tuple(int(x) for x in px) == acc for px in solid), piece
    nw = np.asarray(Image.open(THEME / "select_nw.png").convert("RGBA"))
    assert nw[0, 0, 3] == 0, "the outer corner of the row is rounded (transparent)"
    assert nw[nw.shape[0] - 1, nw.shape[1] - 1, 3] == 255
    assert np.asarray(Image.open(THEME / "select_c.png").convert("RGBA"))[0, 0, 3] == 255


def test_the_row_geometry_is_the_mocks():
    """The mock's row (box 640 x 60, pitch 60) is what theme.txt makes: item height plus the box's two borders is the row."""
    menu = [p for k, p in components(theme_text()) if k == "boot_menu"][0]
    border = Image.open(THEME / "select_nw.png").size[0]
    assert int(menu["item_height"]) + 2 * border == grub_theme.ROW_H == 60
    assert int(menu["item_height"]) + int(menu["item_spacing"]) == grub_theme.ROW_PITCH == 60
    assert int(menu["width"]) == grub_theme.ROW_W == 640
    assert menu["left"] == "50%-320" and menu["top"] == f"{round(grub_theme.ROWS_TOP_F * 100)}%"
    assert menu["icon_width"] == "0" and menu["scrollbar"] == "false"


def test_the_bar_is_listed_before_its_track_and_is_tall_enough_for_grub():
    comps = components(theme_text())
    bars = [i for i, (k, p) in enumerate(comps) if k == "progress_bar"]
    tracks = [i for i, (k, p) in enumerate(comps) if k == "image" and p.get("file") == "bartrack.png"]
    assert len(bars) == 1 and len(tracks) == 1 and bars[0] < tracks[0], "GRUB draws the first-listed component on top"
    bar = comps[bars[0]][1]
    assert bar["id"] == "__timeout__"
    assert int(bar["height"]) >= 28, "GRUB makes a progress bar at least 28 px high whatever the theme says"
    assert (int(bar["width"]), int(bar["height"])) == Image.open(THEME / "bartrack.png").size == (grub_theme.BAR_W, grub_theme.BAR_H)
    assert bar["left"] == comps[tracks[0]][1]["left"] and bar["top"] == comps[tracks[0]][1]["top"]


def test_the_frame_pieces_of_the_bar_are_invisible_and_keep_the_fill_inside_the_track():
    sizes = {p: Image.open(THEME / f"bar_{p}.png").size for p in NINE}
    assert sizes["nw"] == (grub_theme.BAR_PAD, grub_theme.BAR_PAD) and sizes["se"] == (grub_theme.BAR_PAD, grub_theme.BAR_PAD)
    for p in NINE:
        assert np.asarray(Image.open(THEME / f"bar_{p}.png").convert("RGBA"))[:, :, 3].max() == 0, p
    hl = Image.open(THEME / "barhl_nw.png").size
    inner = grub_theme.BAR_H - 2 * grub_theme.BAR_PAD
    assert inner >= 12 and hl[0] <= 4


def test_the_countdown_line_is_a_closed_sentence_with_one_number_and_a_short_unit():
    comps = components(theme_text())
    label = [p for k, p in comps if k == "label" and p.get("id") == "__timeout__"][0]
    assert label["text"] == "Starts by itself in %d s."
    assert label["text"].count("%d") == 1 and label["text"].rstrip()[-1] in ".!?:"
    assert label["align"] == "center"


def test_the_hint_line_is_the_closed_sentence_of_the_mock():
    labels = [p for k, p in components(theme_text()) if k == "label" and "id" not in p]
    assert [p["text"] for p in labels] == ["Press E to change how nisse starts."]


def test_nothing_on_screen_names_a_kernel_or_an_option():
    text = theme_text()
    assert not re.search(r"vmlinuz|rootflags|subvol|\.fc4|--id|root=", text)


def test_the_logo_is_the_stacked_logo_140_wide_above_the_menu():
    logo = Image.open(THEME / "logo.png")
    assert logo.size[0] == 140 and abs(logo.size[1] / 140 - 680 / 640) < 0.03
    comp = [p for k, p in components(theme_text()) if k == "image" and p.get("file") == "logo.png"][0]
    assert comp["left"] == "50%-70" and comp["top"] == f"{round(grub_theme.LOGO_TOP_F * 100)}%"


def test_the_fonts_are_static_nunito_regular_and_bold_and_theme_txt_asks_only_for_them():
    from fontTools.ttLib import TTFont
    for name, weight in (("Nunito-Regular.ttf", 400), ("Nunito-SemiBold.ttf", 600)):
        f = TTFont(str(THEME / name))
        assert "fvar" not in f, f"{name} must be a static instance (GRUB cannot pick a weight)"
        assert f["OS/2"].usWeightClass == weight
        assert f["name"].getDebugName(1).startswith("Nunito")
    asked = set(re.findall(r'(?:font|item_font|selected_item_font|terminal-font)\s*[:=]\s*"([^"]+)"', theme_text()))
    # the editor and the command line (E, C) draw in GRUB's own terminal font, Unifont, which has the box-drawing characters
    assert asked == set(grub_theme.font_names()) | {grub_theme.TERMINAL_FONT}, asked
    for n in asked - {grub_theme.TERMINAL_FONT}:
        assert re.fullmatch(r"Nunito (Regular|SemiBold Regular) \d+", n), n


def test_the_mock_is_what_the_theme_draws():
    """The GRUB mock is redrawn for GRUB's left-aligned rows: the same geometry as theme.txt, the same words."""
    svg = boot_mocks.grub_menu_svg("installed")
    for words in ("nisse", "Basic Graphics Mode", "Computer Settings", "More Ways to Start", "Starts by itself in 4 s.",
                  "Press E to change how nisse starts."):
        assert f">{words}<" in svg, words
    assert ">Start from Earlier Snapshots<" not in svg        # N-901d: it moved inside More Ways to Start, so the menu stays four rows
    live = boot_mocks.grub_menu_svg("live")
    assert ">Start from Earlier Snapshots<" not in live and ">More Ways to Start<" in live and ">Install nisse<" in live and ">Basic Graphics Mode<" in live
    assert f'width="{grub_theme.ROW_W}" height="{grub_theme.ROW_H}"' in svg
    # the rows are centered (N-502c): the words sit in the middle of the screen
    assert 'text-anchor="start"' not in svg


def test_the_texts_follow_the_naming_and_wording_rules():
    texts = ["nisse", "Start from Earlier Snapshots", "Computer Settings", "More Ways to Start",
             "Check This Media and Start nisse", "Basic Graphics Mode"]
    for t in texts:
        assert CAPITAL not in t and t.isascii()
        assert grub_theme.is_headline(t), t        # short strings are headline case (N-501c)
    assert grub_theme.COUNTDOWN.endswith(".") and grub_theme.HINT.endswith(".")   # sentences end with punctuation (N-501b)


def test_the_files_are_ascii_and_the_generator_makes_the_committed_folder(tmp_path):
    for p in THEME.glob("*.txt"):
        assert p.read_text(encoding="ascii")
    grub_theme.render_all(tmp_path)
    assert sorted(p.name for p in tmp_path.iterdir()) == sorted(grub_theme.theme_files())
    assert (tmp_path / "theme.txt").read_text(encoding="ascii") == theme_text()
    for p in tmp_path.glob("*.png"):
        assert p.read_bytes() == (THEME / p.name).read_bytes(), f"{p.name} differs from the committed copy: rerun tools/art/grub_theme.py"


# ---- N-502c: the rows are centered by padding their titles (GRUB's menu has no alignment property)

FIXED_TITLES = ["nisse", "Computer Settings", "More Ways to Start", "Start from Earlier Snapshots", "Go Back to the Last Good Version",
                "Check This Media and Start nisse", "Basic Graphics Mode", "Install nisse", "Start nisse with a Serial Console"]


def test_the_font_width_model_matches_what_freetype_draws():
    """The padding is worked out from the font's advance widths; check them against PIL/FreeType drawing the same text (the ink is
    narrower than the advance by the side bearings, a few px at most)."""
    from PIL import ImageFont
    for weight, name in (("Regular", "Nunito-Regular.ttf"), ("SemiBold", "Nunito-SemiBold.ttf")):
        font = ImageFont.truetype(str(THEME / name), grub_theme.ITEM_SIZE)
        for title in FIXED_TITLES:
            left, _t, right, _b = font.getbbox(title)
            ink = right - left
            adv = grub_theme.advance(title, weight)
            assert -8 <= adv - ink <= 14, (weight, title, adv, ink)


def test_every_fixed_title_is_centered_within_a_space_or_so_in_both_weights():
    for title in FIXED_TITLES:
        for weight in ("Regular", "SemiBold"):
            assert abs(grub_theme.center_error(title, weight)) <= 12, (title, weight, grub_theme.center_error(title, weight))


def test_padded_titles_are_ascii_spaces_then_the_words_and_fit_the_row():
    for title in FIXED_TITLES:
        p = grub_theme.padded(title)
        assert p.endswith(title) and p[: len(p) - len(title)] == " " * grub_theme.pad_count(title) and p.isascii()
        assert grub_theme.advance(p, "SemiBold") <= grub_theme.TEXT_W, title
    assert grub_theme.pad_count("nisse") > grub_theme.pad_count("Computer Settings") > grub_theme.pad_count("More Ways to Start") - 1


def test_the_fallback_font_is_8_px_a_character_and_its_padding_centers_each_title():
    # N-901m: with Secure Boot on GRUB refuses every font file and draws the menu in its own fixed font, 8 px a character (measured on
    # docs/screenshots/n901h-grub-uefi-secureboot-fonts-missing.png: "Computer Settings", 17 characters, spans 136 px); a space is 8 px too
    assert grub_theme.FALLBACK_ADV == 8
    for title in FIXED_TITLES:
        n = grub_theme.fallback_pad_count(title)
        assert n == (grub_theme.TEXT_W - 8 * len(title) + 8) // 16   # half the free room in spaces, rounded to the nearest
        left = n * 8
        right = grub_theme.TEXT_W - left - 8 * len(title)
        assert abs(left - right) <= 8, (title, left, right)          # centered within one space
        assert grub_theme.fallback_padded(title) == " " * n + title
    # the shorter the words the more padding; the same rule as the Nunito padding
    assert grub_theme.fallback_pad_count("nisse") > grub_theme.fallback_pad_count("Computer Settings") > grub_theme.fallback_pad_count("More Ways to Start") - 1


def test_the_live_menu_template_uses_the_padded_titles():
    # N-901m: every title is a variable that holds its padding; it is the Nunito padding when the theme's font loaded and the fallback padding when
    # GRUB refused it (Secure Boot)
    text = (ROOT / "build/kiwi/nisse/grub-x86.cfg.iso-template").read_text(encoding="ascii")
    titles = re.findall(r'(?:menuentry|submenu) "([^"]*)"', text)
    assert titles
    sets = dict(re.findall(r'^set (pad_\w+)="( *)"$', text, re.M))
    falls = dict(re.findall(r'^[ \t]+set (pad_\w+)="( *)"$', text, re.M))
    for t in titles:
        m = re.fullmatch(r"\$\$\{(pad_\w+)\}(.+)", t)
        assert m, f"title is not padding variable plus words: {t!r}"
        var, words = m.groups()
        assert sets[var] == " " * grub_theme.pad_count(words), (var, words, "the Nunito padding")
        assert falls[var] == " " * grub_theme.fallback_pad_count(words), (var, words, "the fallback padding")


def test_the_live_menu_picks_the_fallback_padding_when_the_font_does_not_load():
    text = (ROOT / "build/kiwi/nisse/grub-x86.cfg.iso-template").read_text(encoding="ascii")
    assert re.search(r"if ! loadfont \$\$\{nisse_theme\}/nunito-regular-28\.pf2; then\s+set nisse_sb=1", text)
    assert text.count('if [ "$$nisse_sb" = 1 ]; then') >= 1


def test_the_installed_menu_snippets_use_the_padded_titles():
    for rel, want in (("packaging/rpm/nisse-boot/30_nisse_firmware", "Computer Settings"), ("packaging/rpm/nisse-boot/35_nisse_more_ways", "More Ways to Start"),
                      ("packaging/rpm/nisse-boot/35_nisse_more_ways", "Start from Earlier Snapshots"),
                      ("packaging/rpm/nisse-boot/11_nisse_snapshots", "Go Back to the Last Good Version")):
        text = (ROOT / rel).read_text(encoding="ascii")
        # N-901m: the script asks the helper for the count (the Nunito count is the argument; Secure Boot changes it) and fills a placeholder
        m = re.search(r"nisse_pad_count '" + re.escape(want) + r"' (\d+)\)", text)
        assert m and int(m.group(1)) == grub_theme.pad_count(want), f"{rel}: {want} is not centered"
        assert re.search(r"['](@PAD\w*@)" + re.escape(want) + r"['] ", text), f"{rel}: the title is not a placeholder plus the words"


def test_the_boot_menu_helper_has_the_themes_row_text_width():
    text = (ROOT / "packaging/rpm/nisse-boot/nisse-boot-pad").read_text(encoding="ascii")
    m = re.search(r"^nisse_text_w=(\d+)$", text, re.M)
    assert m and int(m.group(1)) == grub_theme.TEXT_W
    assert grub_theme.FALLBACK_ADV == 8 and "8 * ${#1} + 8) / 16" in text   # the model's rule: (TEXT_W - 8 * len + 8) // 16


def test_the_main_kernel_row_is_padded_with_no_break_spaces_because_the_boot_loader_spec_strips_spaces():
    """GRUB's BootLoaderSpec parser drops every space or tab after the key, so the title of the main row (a BLS file) is padded with
    U+00A0, written as an escape so the script stays ASCII."""
    text = (ROOT / "packaging/rpm/nisse-boot/nisse-boot").read_text(encoding="ascii")
    m = re.search(r"^main_pad=(\d+)$", text, re.M)
    assert m and int(m.group(1)) == grub_theme.pad_count("nisse")
    assert chr(92) + "302" + chr(92) + "240" in text


def test_the_mock_rows_are_centered():
    svg = boot_mocks.grub_menu_svg("installed")
    assert 'text-anchor="start"' not in svg
    assert svg.count(f'x="{boot_mocks.W / 2}"') >= 4


# ---- N-502b: one layout that fits every screen size (GRUB cannot tell which mode it got, so there is one theme)

SIZES = grub_theme.SIZES


def test_vertical_positions_are_percentages_of_the_screen_so_the_spacing_follows_the_screen():
    comps = components(theme_text())
    for kind, props in comps:
        if kind in ("image", "label", "progress_bar", "boot_menu") and props.get("top"):
            assert props["top"].endswith("%"), (kind, props)


def test_nothing_overlaps_or_leaves_the_screen_at_any_supported_size():
    for W, H in SIZES:
        boxes = grub_theme.layout(W, H, rows=4)
        names = ["logo", "rows", "countdown", "bar", "hint"]
        for n in names:
            x0, y0, x1, y1 = boxes[n]
            assert 0 <= x0 and x1 <= W and 0 <= y0 and y1 <= H, (W, H, n, boxes[n])
        for a, b in zip(names, names[1:]):
            assert boxes[b][1] - boxes[a][3] >= 6, (W, H, a, b, boxes[a], boxes[b])


def test_the_countdown_bar_stays_the_same_size_and_centered_at_every_size():
    for W, H in SIZES:
        x0, y0, x1, y1 = grub_theme.layout(W, H)["bar"]
        assert (x1 - x0, y1 - y0) == (grub_theme.BAR_W, grub_theme.BAR_H)
        assert abs((x0 + x1) / 2 - W / 2) <= 1


def test_the_four_row_menu_fits_a_720_line_screen_with_room_to_spare():
    boxes = grub_theme.layout(1280, 720, rows=4)
    assert boxes["hint"][3] <= 720 - 12
    assert boxes["rows"][3] - boxes["rows"][1] == 3 * grub_theme.ROW_PITCH + grub_theme.ROW_H


def test_the_four_row_menu_fits_the_mini_pcs_1024_by_600_panel_with_every_gap_clear():
    """N-901h: the salvaged POS unit's panel is 1024 x 600. The one theme (GRUB cannot pick by size) is compact enough for it: the logo, the rows, the
    countdown, the bar and the hint each keep at least 12 px from the next and 12 px from the bottom edge, and the logo is 140 px wide."""
    assert (1024, 600) in SIZES
    boxes = grub_theme.layout(1024, 600, rows=4)
    names = ["logo", "rows", "countdown", "bar", "hint"]
    for a, b in zip(names, names[1:]):
        assert boxes[b][1] - boxes[a][3] >= 12, (a, b, boxes[a], boxes[b])
    assert boxes["hint"][3] <= 600 - 12
    assert grub_theme.LOGO_W == 140


def test_the_font_sizes_are_the_ones_the_layout_was_made_for():
    assert grub_theme.ITEM_SIZE == 28 and grub_theme.COUNTDOWN_SIZE == 22 and grub_theme.HINT_SIZE == 18
    for w in ("Regular", "SemiBold"):
        assert grub_theme.advance(" ", w) == 7, "the selected row's space must equal the others' (padding means the same in both)"


# ---- N-502d: no black box over the menu while nisse loads

def top_level(text):
    """The global 'key: "value"' lines of theme.txt (the ones outside the '+ kind { ... }' blocks)."""
    outside = re.sub(r"^\+ \w+ \{.*?^\}", "", text, flags=re.S | re.M)
    return {k: v for k, v in re.findall(r'^([\w-]+):\s*"([^"]*)"\s*$', outside, re.M)}


def test_grubs_terminal_window_is_the_whole_screen_so_starting_nisse_leaves_no_box():
    """GRUB clears its terminal window just before it runs the chosen entry, and clears it in black: only the gfxterm_background
    module can change that color, and the UEFI GRUB has it neither built in nor on the disc (seen 2026-12-06). GRUB's own window is
    the middle 70% of the screen, so starting nisse left a black box over the menu until the splash (N-502d). As the whole screen,
    the clearing makes the screen dark instead, and the editor (E) and the command line (C) fill the screen. No border: on a small
    screen GRUB shrinks the window by six borders and a frame would come back."""
    keys = top_level(theme_text())
    assert (keys.get("terminal-left"), keys.get("terminal-top")) == ("0", "0"), keys
    assert (keys.get("terminal-width"), keys.get("terminal-height")) == ("100%", "100%"), keys
    assert keys.get("terminal-border") == "0", keys
    assert keys.get("terminal-font") == grub_theme.TERMINAL_FONT


def test_the_editor_and_command_line_get_their_80_by_24_characters_at_every_size():
    """GRUB keeps the window at least 80 columns and 24 lines of the terminal font (Unifont, 8 x 16) or it re-centers a smaller one."""
    for W, H in SIZES:
        assert 80 * 8 <= W and 24 * 16 <= H, (W, H)


def test_the_basic_graphics_row_is_padded_to_center_with_no_break_spaces_like_the_main_row():
    """N-901d: the installed menu's Basic Graphics Mode row is a BLS copy too, so it is padded with U+00A0; the count is the model's."""
    text = (ROOT / "packaging/rpm/nisse-boot/nisse-boot").read_text(encoding="ascii")
    m = re.search(r"^basic_pad=(\d+)$", text, re.M)
    assert m and int(m.group(1)) == grub_theme.pad_count("Basic Graphics Mode")
