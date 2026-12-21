#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Mock screens for the boot-to-desktop surfaces (ledger N-412): GRUB menu, Plymouth boot screen, Plasma splash, login, lock and
logout screens, drawn from the Ember palette and the nisse assets so Bert can gate the look before N-501 to N-505 build them.

Each mock is one 1920 x 1080 SVG (text in Nunito, embedded when rendered); nothing here ships. The pieces the later tasks reuse
are the same drawings: `xp_bar` (the slim track with three Ember blocks Bert asked for: "a progress bar similar to Windows XP's
boot") and the layouts. A GRUB theme can draw a countdown bar for the menu timeout but not an animation, so GRUB shows the bar as
that countdown and Plymouth animates the blocks (N-502 verifies what GRUB can do).

    python tools/art/boot_mocks.py [--out DIR]      writes DIR/<name>.png for every mock and DIR/sheet.png (needs Playwright)
"""
import base64
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import wallpaper  # noqa: E402

PALETTE = json.loads((ROOT / "assets" / "palette" / "ember.json").read_text(encoding="ascii"))
FONT = ROOT / "assets" / "fonts" / "Nunito" / "Nunito[wght].ttf"
OUT = ROOT / "assets" / "art" / "boot"
W, H = 1920, 1080
LF = chr(10)


def d(name):
    return PALETTE["dark"][name]["hex"].lower()


def lt(name):
    return PALETTE["light"][name]["hex"].lower()


def uri(path, recolor=None):
    data = pathlib.Path(path).read_text(encoding="ascii")
    for a, b in (recolor or {}).items():
        data = data.replace(a, b)
    return "data:image/svg+xml;base64," + base64.b64encode(data.encode("ascii")).decode()


def svg_uri(svg_text):
    return "data:image/svg+xml;base64," + base64.b64encode(svg_text.encode("ascii")).decode()


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def text(x, y, s, size, fill, weight=400, anchor="middle", opacity=None):
    op = f' fill-opacity="{opacity}"' if opacity is not None else ""
    return (f'<text x="{x}" y="{y}" font-family="Nunito, sans-serif" font-size="{size}" font-weight="{weight}" '
            f'text-anchor="{anchor}" fill="{fill}"{op}>{esc(s)}</text>')


def image(href, x, y, w, h, extra=""):
    return f'<image href="{href}" x="{x}" y="{y}" width="{w}" height="{h}"{extra}/>'


def rect(x, y, w, h, fill, rx=0, stroke=None, sw=0, opacity=None):
    st = f' stroke="{stroke}" stroke-width="{sw}"' if stroke else ""
    op = f' fill-opacity="{opacity}"' if opacity is not None else ""
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}"{st}{op}/>'


# ---- the pieces

def xp_bar(cx, cy, w, phase, h=26, mode="dark", clip_id="bar"):
    """The slim track with three flat Ember blocks sliding through it (the boot bar, N-412). phase 0..1 is how far they have gone."""
    track = d("surface") if mode == "dark" else lt("paper")
    edge = d("outline") if mode == "dark" else lt("outline")
    accent = d("accent") if mode == "dark" else lt("accent")
    x0, y0 = cx - w / 2, cy - h / 2
    pad = 6
    ix, iy, iw, ih = x0 + pad, y0 + pad, w - 2 * pad, h - 2 * pad
    bw, gap, n = 34, 7, 3
    total = n * bw + (n - 1) * gap
    left = ix - total + phase * (iw + total)
    blocks = "".join(rect(round(left + i * (bw + gap), 1), iy, bw, ih, accent, rx=3) for i in range(n))
    return (f'<clipPath id="{clip_id}"><rect x="{ix}" y="{iy}" width="{iw}" height="{ih}" rx="3"/></clipPath>'
            + rect(x0, y0, w, h, track, rx=h / 2, stroke=edge, sw=2)
            + f'<g clip-path="url(#{clip_id})">{blocks}</g>')


def countdown_bar(cx, cy, w, fraction, h=26, clip_id="cd"):
    """GRUB's timeout bar: the same track, filled from the left as the timeout runs out (a GRUB theme can draw this)."""
    x0, y0 = cx - w / 2, cy - h / 2
    pad = 6
    ix, iy, iw, ih = x0 + pad, y0 + pad, w - 2 * pad, h - 2 * pad
    return (f'<clipPath id="{clip_id}"><rect x="{ix}" y="{iy}" width="{iw}" height="{ih}" rx="3"/></clipPath>'
            + rect(x0, y0, w, h, d("surface"), rx=h / 2, stroke=d("outline"), sw=2)
            + f'<g clip-path="url(#{clip_id})">{rect(ix, iy, round(iw * fraction, 1), ih, d("accent"), rx=3)}</g>')


STACKED_REVERSE = ROOT / "assets" / "logo" / "svg" / "nisse-lockup-stacked-reverse.svg"      # 640 x 680, Paper
STACKED_INK = ROOT / "assets" / "logo" / "svg" / "nisse-lockup-stacked.svg"                  # Ink, for light screens
ICON_REVERSE = ROOT / "assets" / "logo" / "svg" / "nisse-icon-reverse.svg"
N_REVERSE = ROOT / "assets" / "logo" / "n" / "svg" / "nisse-n-reverse.svg"
N_INK = ROOT / "assets" / "logo" / "n" / "svg" / "nisse-n.svg"
COMET = ROOT / "assets" / "art" / "comet" / "svg" / "nisse-comet.svg"                        # 136 box, Paper
AVATAR = ROOT / "assets" / "art" / "avatars" / "svg" / "nisse-avatar-artist.svg"


def lockup(cx, top, width, mode="dark"):
    h = width * 680 / 640
    return image(uri(STACKED_REVERSE if mode == "dark" else STACKED_INK), cx - width / 2, top, width, round(h, 1))


def icon_power(cx, cy, size, color):
    k = size / 100
    return (f'<g transform="translate({cx - size / 2},{cy - size / 2}) scale({k})" fill="none" stroke="{color}" stroke-width="8" '
            f'stroke-linecap="round" stroke-linejoin="round"><path d="M50 18 L50 48"/><path d="M31 30 A28 28 0 1 0 69 30"/></g>')


def icon_restart(cx, cy, size, color):
    k = size / 100
    return (f'<g transform="translate({cx - size / 2},{cy - size / 2}) scale({k})" fill="none" stroke="{color}" stroke-width="8" '
            f'stroke-linecap="round" stroke-linejoin="round"><path d="M72 36 A26 26 0 1 0 76 54"/><path d="M74 20 L74 38 L56 38"/></g>')


def icon_sleep(cx, cy, size, color):
    k = size / 100
    return (f'<g transform="translate({cx - size / 2},{cy - size / 2}) scale({k})" fill="none" stroke="{color}" stroke-width="8" '
            f'stroke-linecap="round" stroke-linejoin="round"><path d="M58 14 A38 38 0 1 0 86 62 A30 30 0 0 1 58 14 Z"/></g>')


def icon_other(cx, cy, size, color):
    k = size / 100
    return (f'<g transform="translate({cx - size / 2},{cy - size / 2}) scale({k})" fill="none" stroke="{color}" stroke-width="8" '
            f'stroke-linecap="round" stroke-linejoin="round"><rect x="12" y="24" width="76" height="22" rx="4"/>'
            f'<rect x="12" y="54" width="76" height="22" rx="4"/><path d="M24 35 H44"/><path d="M24 65 H34 M42 65 H52"/></g>')


def icon_logout(cx, cy, size, color):
    k = size / 100
    return (f'<g transform="translate({cx - size / 2},{cy - size / 2}) scale({k})" fill="none" stroke="{color}" stroke-width="8" '
            f'stroke-linecap="round" stroke-linejoin="round"><path d="M42 24 H26 V76 H42"/><path d="M40 50 H78"/><path d="M66 38 L78 50 L66 62"/></g>')


def frame(body, bg, size=None):
    w, h = size or (W, H)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}">' + LF
            + f'  <rect width="{w}" height="{h}" fill="{bg}"/>' + LF + f'  {body}' + LF + '</svg>' + LF)


# ---- the surfaces

def grub_menu_svg(kind="installed", size=None):
    """The GRUB menu as the nisse theme draws it (N-502; the rows are centered by padding their titles, N-502c; one layout fits every
    screen size, N-502b: the pieces keep their size and the spacing follows the screen's height). The geometry is the theme's
    (tools/art/grub_theme.py). Installed: nisse, Basic Graphics Mode, Computer Settings and More Ways to Start (the snapshots are inside it, N-901d). Live (the ISO):
    nisse, Install nisse, Basic Graphics Mode and More Ways to Start (Computer Settings is inside it, N-901e). The countdown line and bar are the timeout's."""
    import grub_theme as gt
    w, h = size or (W, H)
    # N-901d: four rows installed and live; Start from Earlier Snapshots is inside More Ways to Start (the theme fits four rows)
    rows = ["nisse", "Basic Graphics Mode", "Computer Settings", "More Ways to Start"]
    if kind == "live":
        # N-901e: the live ISO offers the install-only start in place of Computer Settings (which is inside More Ways to Start there)
        rows = ["nisse", "Install nisse", "Basic Graphics Mode", "More Ways to Start"]
    box = gt.layout(w, h, rows=len(rows))
    b = [lockup(w / 2, box["logo"][1], gt.LOGO_W)]
    x, y0 = box["rows"][0], box["rows"][1]
    for i, label in enumerate(rows):
        y = y0 + i * gt.ROW_PITCH
        if i == 0:
            b.append(f'<rect x="{x}" y="{y}" width="{gt.ROW_W}" height="{gt.ROW_H}" rx="{gt.ROW_BORDER}" fill="{d("accent")}"/>')
            b.append(text(w / 2, y + 39, label, gt.ITEM_SIZE, d("on-accent"), 600))
        else:
            b.append(text(w / 2, y + 39, label, gt.ITEM_SIZE, d("text"), 400))
    b.append(text(w / 2, box["countdown"][1] + 24, gt.COUNTDOWN.replace("%d", "4"), gt.COUNTDOWN_SIZE, d("text-muted")))
    b.append(countdown_bar(w / 2, box["bar"][1] + gt.BAR_H / 2, gt.BAR_W, 0.6, h=gt.BAR_H))
    b.append(text(w / 2, box["hint"][1] + 20, gt.HINT, gt.HINT_SIZE, d("text-muted")))
    return frame("".join(b), d("base"), (w, h))


def plymouth(phase=0.5):
    b = [lockup(W / 2, 250, 300), xp_bar(W / 2, 760, 420, phase, h=30)]
    return frame("".join(b), d("base"))


def splash(mode):
    bg = d("base") if mode == "dark" else lt("paper")
    n = N_REVERSE if mode == "dark" else N_INK
    accent = d("accent") if mode == "dark" else lt("accent")
    comet = uri(COMET, {d("text"): accent} if mode == "dark" else {d("text"): accent})
    b = [image(comet, W / 2 - 220, H / 2 - 220, 440, 440), image(uri(n), W / 2 - 130, H / 2 - 130, 260, 260)]
    return frame("".join(b), bg)


def _wall(mode):
    return image(svg_uri(wallpaper.scene(W, H, mode)), 0, 0, W, H)


def login(mode="dark"):
    """The login screen as Plasma Login Manager really draws it (N-503: Bert chose to keep Plasma's own greeter, no fork). nisse sets the
    wallpaper (blurred as soon as someone touches a key) and, through the system default, the colors, the font and the icons; the layout
    is Plasma's: the clock and the date, the round avatar with its ring, the name, the password box with its eye and the arrow, and
    Sleep, Restart, Shut Down and Other at the bottom. Dark only: the greeter has one look, the system default. The greeter tints its
    text warmer than the palette's Paper; the mock keeps to the palette."""
    ink, soft, field, edge = d("text"), d("text-muted"), d("surface-2"), d("outline")
    cx = W / 2
    b = [f'<defs><filter id="soft" x="-5%" y="-5%" width="110%" height="110%"><feGaussianBlur stdDeviation="14"/></filter></defs>',
         f'<g filter="url(#soft)">{_wall("dark")}</g>', rect(0, 0, W, H, d("base"), opacity=0.25)]
    b.append(text(cx, 190, "9:41 PM", 150, ink, 400))
    b.append(text(cx, 290, "Thursday, November 26, 2026", 36, ink, 400))
    b.append(f'<clipPath id="av"><circle cx="{cx}" cy="440" r="92"/></clipPath>')
    b.append(f'<g clip-path="url(#av)">{image(uri(AVATAR), cx - 92, 348, 184, 184)}</g>')
    b.append(f'<circle cx="{cx}" cy="440" r="92" fill="none" stroke="{ink}" stroke-width="4"/>')
    b.append(text(cx, 580, "tester", 32, ink, 400))
    b.append(rect(cx - 190, 620, 380, 48, field, rx=6, stroke=d("accent"), sw=2))
    b.append(text(cx - 176, 652, "Password", 22, soft, 400, "start"))
    b.append(rect(cx + 200, 620, 48, 48, field, rx=6, stroke=edge, sw=1))
    b.append(text(cx + 224, 652, ">", 26, ink, 400))
    for i, (label, icon) in enumerate((("Sleep", icon_sleep), ("Restart", icon_restart), ("Shut Down", icon_power), ("Other...", icon_other))):
        x = cx - 288 + i * 192
        b.append(icon(x, 960, 56, ink))
        b.append(text(x, 1030, label, 21, soft, 400))
    return frame("".join(b), d("base"))


def lock(mode):
    """The lock screen nobody has touched (N-504; Bert chose to keep Plasma's own lock screen, whose layout a look-and-feel cannot replace):
    the sharp nisse wallpaper under Plasma's clock and date. The clock and date sit above the sun, as in Plasma. The password box, the
    user and the buttons show only after a key press and are Plasma's. No veil, no logo."""
    dark = mode == "dark"
    ink = d("text") if dark else lt("text")
    b = [_wall(mode)]
    b.append(text(W / 2, 190, "12:21 AM", 150, ink, 400))
    b.append(text(W / 2, 290, "Friday, November 27, 2026", 36, ink, 400))
    return frame("".join(b), d("base") if dark else lt("paper"))


def logout(mode):
    dark = mode == "dark"
    ink, soft = (d("text"), d("text-muted")) if dark else (lt("text"), lt("text-muted"))
    circle, circle_edge = (d("surface-2"), d("outline")) if dark else (lt("page"), lt("outline"))
    accent, on_accent = (d("accent"), d("on-accent")) if dark else (lt("accent"), lt("on-accent"))
    scrim = rect(0, 0, W, H, d("base") if dark else lt("paper"), opacity=0.82)
    b = [_wall(mode), scrim, text(W / 2, 330, "What would you like to do?", 52, ink, 700)]
    items = [("Log Out", icon_logout, False), ("Restart", icon_restart, False), ("Shut Down", icon_power, True)]
    x = W / 2 - 300
    for label, icon, selected in items:
        if selected:
            b.append(f'<circle cx="{x}" cy="560" r="82" fill="{accent}"/>')
            b.append(icon(x, 560, 62, on_accent))
        else:
            b.append(f'<circle cx="{x}" cy="560" r="82" fill="{circle}" stroke="{circle_edge}" stroke-width="2"/>')
            b.append(icon(x, 560, 62, ink))
        b.append(text(x, 700, label, 30, ink, 700 if selected else 400))
        x += 300
    b.append(text(W / 2, 820, "Shutting down in 30 seconds.", 26, soft))
    b.append(text(W / 2, 900, "Cancel", 30, d("accent-text") if dark else lt("accent"), 700))
    return frame("".join(b), d("base") if dark else lt("paper"))


# name, title for the sheet, builder
SURFACES = [
    ("grub-menu", "GRUB menu (N-502), installed: logo, plain-word entries, countdown", lambda: grub_menu_svg("installed")),
    ("grub-menu-live", "GRUB Menu (N-502), Live ISO", lambda: grub_menu_svg("live")),
    ("grub-menu-1366x768", "GRUB Menu (N-502b), 1366 x 768", lambda: grub_menu_svg("installed", (1366, 768))),
    ("grub-menu-1360x768", "GRUB Menu (N-502b), 1360 x 768", lambda: grub_menu_svg("installed", (1360, 768))),
    ("grub-menu-1280x720", "GRUB Menu (N-502b), 1280 x 720", lambda: grub_menu_svg("installed", (1280, 720))),
    ("grub-menu-1024x768", "GRUB Menu (N-502b), 1024 x 768", lambda: grub_menu_svg("installed", (1024, 768))),
    ("grub-menu-1024x600", "GRUB Menu (N-901h), 1024 x 600", lambda: grub_menu_svg("installed", (1024, 600))),
    ("plymouth-boot", "Plymouth boot screen (N-501): the logo and the sliding-block bar", plymouth),
    ("plymouth-boot-early", "Plymouth, Earlier Frame", lambda: plymouth(0.15)),
    ("plymouth-boot-late", "Plymouth, Later Frame", lambda: plymouth(0.85)),
    ("splash-dark", "Plasma splash after login (N-505), dark: the n and the comet", lambda: splash("dark")),
    ("splash-light", "Plasma Splash, Light", lambda: splash("light")),
    ("login-dark", "Login Screen (N-503)", lambda: login("dark")),
    ("lock-dark", "Lock Screen (N-504)", lambda: lock("dark")),
    ("lock-light", "Lock Screen, Light", lambda: lock("light")),
    ("logout-dark", "Logout, restart and shut down (N-504), dark", lambda: logout("dark")),
    ("logout-light", "Logout Screen, Light", lambda: logout("light")),
]


def size_of(name):
    """The pixel size a mock is drawn at: 1920 x 1080, except the GRUB menu's other screen sizes (N-502b)."""
    tail = name.rsplit("-", 1)[-1]
    if name.startswith("grub-menu-") and "x" in tail:
        w, h = tail.split("x")
        return int(w), int(h)
    return W, H


def build(name):
    for n, _title, fn in SURFACES:
        if n == name:
            return fn()
    raise KeyError(name)


def _html(inner):
    font = base64.b64encode(FONT.read_bytes()).decode()
    return (f'<html><head><style>@font-face{{font-family:"Nunito";src:url(data:font/ttf;base64,{font}) format("truetype");'
            f'font-weight:200 1000;}}body{{margin:0;background:#1b2330}}</style></head><body>{inner}</body></html>')


def render_all(out):
    from playwright.sync_api import sync_playwright
    out = pathlib.Path(out)
    out.mkdir(parents=True, exist_ok=True)
    pngs = {}
    with sync_playwright() as p:
        browser = p.chromium.launch()
        page = browser.new_page(viewport={"width": W, "height": H})
        for name, _title, fn in SURFACES:
            w, h = size_of(name)
            page.set_viewport_size({"width": w, "height": h})
            page.set_content(_html(fn()))
            page.wait_for_timeout(300)
            png = page.screenshot(clip={"x": 0, "y": 0, "width": w, "height": h})
            (out / f"{name}.png").write_bytes(png)
            pngs[name] = png
        # the review sheet: three columns of tiles with captions
        tiles = "".join(
            f'<figure style="margin:0"><img src="data:image/png;base64,{base64.b64encode(pngs[n]).decode()}" width="610" '
            f'style="display:block;border:2px solid {d("outline")}"><figcaption style="font:600 17px Nunito;color:{d("text-muted")};'
            f'margin:6px 0 20px">{esc(t)}</figcaption></figure>' for n, t, _ in SURFACES)
        sheet = (f'<div style="width:1900px;padding:20px 20px 0;background:{d("base")}"><div style="font:800 28px Nunito;color:{d("text")};'
                 f'margin-bottom:14px">nisse boot to desktop: mock screens (N-412)</div>'
                 f'<div style="display:grid;grid-template-columns:repeat(3,610px);gap:0 25px">{tiles}</div></div>')
        page.set_viewport_size({"width": 1900, "height": 1700})
        page.set_content(_html(sheet))
        page.wait_for_timeout(500)
        (out / "sheet.png").write_bytes(page.screenshot(full_page=True))
        browser.close()
    return out


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    out = pathlib.Path(argv[argv.index("--out") + 1]) if "--out" in argv else OUT
    print(f"wrote {len(SURFACES)} mocks and the sheet to {render_all(out)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
