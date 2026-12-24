# The title-bar watch icon: spike result (N-940, task 14)

Bert's request (2026-12-23): every window's title bar gets a small icon (a sparkle inside a magnifying glass), grey by default; a click turns watching on for that
app, which puts it on the watch list. Routes 1 (the "Watch an App" button in New Messages) and 3 (ask the AI) are built and need none of this.

## What was checked, and how

nisse uses Breeze's window decoration (`library=org.kde.breeze` in both looks' `defaults`). The Breeze source for the installed version was fetched with
`dnf download --source plasma-breeze` (plasma-breeze 6.6.4, Fedora 44) and read in the build VM. Nothing below was built or run: this is a reading of the source.

| Route | Result |
|---|---|
| (b) Re-draw an existing optional button (Keep Above, Shade, Context Help) with the new icon through the icon theme | Not possible. `kdecoration/breezebutton.cpp`, `Button::drawIcon()`, draws every glyph with `QPainter` paths in a `switch` on the button type (the `KeepAbove` case is at line 252, `ContextHelp` at 288). The icon theme is not consulted, so no asset can replace a glyph. |
| (a) A decoration plugin with one more button | Possible. The smallest form is a one-patch rebuild of `plasma-breeze`: the patch changes the `drawIcon()` case of one rarely used button type (Keep Above) to draw the sparkle-magnifier glyph, and a KWin script turns that button's press into a `WatchApp` call for the window's desktop file name. It ships as `nisse-breeze` (the same plugin, one patch). |
| (c) A KWin script that floats a small window over each title bar | Possible but not recommended. KWin scripts can show QML (the stock `desktopchangeosd` script does), so an overlay could be placed at the title bar's right end. It is a separate window: it does not follow stacking (it floats over windows that cover its app), it does not follow animations or tiling smoothly, and it duplicates what a decoration button does properly. |

## Cost of (a)

Fedora updates `plasma-breeze` with every Plasma point release (about monthly). A patched copy means a rebuild of one small package per update, a test that the
patch still applies (the build fails loudly when it does not) and a check that the glyph still draws. The decoration plugin API (`KDecoration3`) changes only at
major Plasma releases, so a point release is a rebuild, not a port. The patch is about thirty lines (a path in one `case`, plus a KWin script of about twenty).

## Recommendation

Built 2026-12-24 after Bert's yes to carry the patched Breeze: see "The title-bar watch button" in `docs/ai-native-shell.md`. What follows is the spike's own recommendation.

Routes 1 and 3 already deliver the feature. Build (a) only if Bert wants the icon enough to carry the rebuild: it is filed as N-940b (a ledger task with this
cost). Do not build (c). The decision to carry a patched system package is Bert's, so it is not started here.
