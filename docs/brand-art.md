# Brand art review page

A local page that shows every graphic nisse inherits from Fedora and KDE (512 items in 12 groups in the 2026-12-06 image), with a verdict,
priority and comment per item, and exports one brief of what to draw.

## Run it

    bash tools/brandart/extract_in_vm.sh        # pulls the art out of out/nisse-live.iso (build VM must be up)
    python tools/brandart/previews.py out/brandart
    bash tools/brandart/run.sh                  # starts the server on 127.0.0.1 and opens the browser

Phone or another device on the home network:

    python -u tools/brandart/serve.py --dir out/brandart --port 8765 --lan

It prints a link ending in `?t=TOKEN`. Open that link on the phone. The token sets a cookie; any request without it
gets 403. The token changes on every start. Use `python.exe`, not `python3.exe`: only `python.exe` has an inbound
Windows firewall allow rule on RN-DESKTOP.

## What it keeps

- `out/brandart/comments.json` (autosaved, atomic; `comments.json.bak` is the previous save). A re-extraction replaces
  only `inventory.json` and `assets/`; comments, backups and submissions are left alone.
- The page also mirrors every change to the browser's localStorage and pushes it on the next load if a save failed.
- Comments on items that are no longer in the image are kept and listed separately in the export.

## Export

"Export submission" writes `out/brandart/submission-DATE.md` (plain ASCII) and a `submission-DATE/` folder with copies
of the originals marked redraw or new variant. The first submission is `docs/brand-art-submission-2026-11-05.md`.

## Items that need your eye after the 0.2 image

The 0.2 image replaced the Fedora hot dog sources, so a few ids changed. Comments on these ids no longer match an item:
`installer/anaconda-apps` and `-2` (now nisse-branding art), `logos/distributor-logo-nisse-apps*` (renamed), `boot/charge`.
They are listed under "Comments on items no longer in this image" in the next export.

## Re-extraction from the 2026-12-06 image (N-416)

512 items in 12 groups. Every graphic nisse inherits is now either replaced (a nisse package owns it) or accepted in
`tools/brandart/accepted.toml`. `tools/brandart/accepted.py` checks that; `extract_in_vm.sh` runs it after each
re-extraction and fails with a list if anything is left. Bert decided on 2026-12-07:

- KDE's Breeze icons, Plasma theme, Breeze cursors and Ocean sounds are accepted as whole sets.
- KDE's own wallpaper collection (`plasma-workspace-wallpapers`, 36 wallpapers) is left out of the image instead. Until
  the next build, the check lists those 36; nothing else is left.
- Fedora's three global themes (`plasma-lookandfeel-fedora`) stay and are accepted: `plasma-workspace` requires them.

Read from those answers (rulings, marked in `accepted.toml`): Breeze color schemes, Breeze's global themes and Breeze's
own wallpaper Next count as part of the Plasma theme; Dolphin's and LibreOffice's icons count as part of the icons.
The keyboard layout picture of Plymouth's spinner theme is accepted by name: Bert marked it keep.

Where these rulings overrule a verdict on the page: Bert marked redraw or new variant on the splash pieces and previews of KDE's
Breeze global themes (`boot/usr-share-plasma-look-and-feel-org-kde-breeze-desktop-*`, owned by plasma-workspace) and of Fedora's
three themes. Fedora's were then kept and accepted by Bert outright; the Breeze ones are accepted by the ruling above, so they
stay as KDE ships them. nisse's own splash (N-505) is what nisse shows; these are only the other themes offered in Settings.

Fedora's own wallpaper (F44, with the links Default and Fedora) was in the image too and the inventory did not list it: its
pictures are `.jxl` files, which the wallpaper patterns do not match. The image test (`tests/iso/test_iso_contents.sh`) found it
by allowing no wallpaper folder but nisse's and Next. Its packages are left out like KDE's collection (desktop-backgrounds-kde,
f44-backgrounds-kde, f44-backgrounds-base); nisse-wallpaper provides `system-backgrounds-kde`, which kde-settings-plasma requires.

Two avatar-group files, `mascot_konqi_3rdparty.svg` and `fedora-loves-kde.svg`, left the image with the Welcome Center
packages (N-508); they are out of `surfaces.toml`.

Nine comments no longer match an item. Where their subjects went:

| Comment id | Where it went |
|---|---|
| `logos/distributor-logo-nisse-apps`, `-2`, `-3`, `-4` | The same four files, now ids by size (`logos/distributor-logo-nisse-512x512`, `-256x256`, `-48x48`, `-16x16`), all owned by nisse-branding. |
| `installer/anaconda-apps`, `-2` | `installer/anaconda-49x49` and `installer/anaconda-96x96`, owned by nisse-branding. |
| `boot/charge` | Plymouth's charge theme is not in the image; nisse's own Plymouth theme replaced it. |
| `installer/gnome-splash` | `/usr/share/pixmaps/splash/gnome-splash.png` is not in the image. |
| `avatars/fedora-loves-kde` | Left with plasma-welcome-fedora (N-508); nisse's sticker is in the nisse-avatars package. |
