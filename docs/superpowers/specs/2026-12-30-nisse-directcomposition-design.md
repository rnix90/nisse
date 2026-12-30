# DirectComposition for nisse's Wine (N-927q)

**Status:** approved, all 7 parts (Bert, 2026-12-30). **Part of:** N-927p (the programs people miss most). **Source:** Bert, 2026-12-29: "We're aiming big if it's worth it", and "When in doubt, go
ahead and include something. It might be helpful in a future app."

## What it is for

On Windows a program can hand over pictures (pages, video, panels), say how they lie on each other, and Windows puts them together on the screen. That is DirectComposition. Web pages inside
programs (WebView2) are drawn this way. Power BI Desktop is the first program that cannot do without: its window is there, its database engine runs and is signed in, and its page ends with
Chromium's own words "Restarting GPU process due to unrecoverable error. IDXGIFactory2::CreateSwapChainForComposition failed: Not implemented" (measured 2026-12-30). The same page part is in
Fusion 360, Creative Cloud, ArcGIS Pro, QuickBooks, Teams and the new Outlook; those get by with a fallback today, or were not tried yet.

## What is there already

- **The drawing.** Patch 0020 (from wine-altars, reviewed) draws whole trees of pictures onto a window for the newer sister of DirectComposition, Windows.UI.Composition: place, size, turning,
  clipping, opacity, shadows, simple effects. Teams' title bar comes from it. A window whose composition is see-through is patch 0033.
- **The objects of DirectComposition** (visuals, clips, transforms) are kept but never drawn, and only the oldest of its three device interfaces is there. Chromium asks for a newer one.
- **A small interface between a swap chain and the composition**, which says "there is a new picture" and hands it over. Wine's own Direct3D speaks it. DXVK, which programs really get, does not,
  and refuses to make such a swap chain.

## The parts, in order

Each part ends with a probe whose answers were measured on Windows, and with the programs that waited for it.

1. **nisse's own DXVK** (new package `nisse-dxvk`): the released sources, built here, with one patch: a swap chain for composition. It keeps a few pictures on the graphics card and tells the
   composition about each new one; it needs no window. Today DXVK comes out of Proton-GE's package. Proton-GE keeps its own.
2. **The trees are drawn.** The newer device interfaces, and the visuals of DirectComposition go through the drawing of patch 0020 instead of a second one. A commit draws, and so does a swap
   chain that has a new picture. This should bring up Power BI's page.
3. **Surfaces**, which a program draws parts of (BeginDraw and EndDraw), and large ones that exist only where they were drawn. The newer sister has them; they are shared.
4. **Between processes.** A page is drawn by another process than the one that shows it: surfaces and swap chains by handle, and a visual that is shared.
5. **Timing.** When a commit is on the screen and when the next frame is due. Chromium paces video and scrolling by it.
6. **Speed.** One picture that fills the window and hides all below it goes to the screen without being copied twice. Measured with a video and with scrolling, on the living room computer when
   it is free, and on a computer without a graphics card.
7. **Direct2D's effects** (blur, color, cross fade, shadow; built 2026-12-30, patches 0056 and 0057). Wine has none at all, and it shows in the composition too. Affinity and Adobe's programs use them. Last, because nothing waits for it
   yet that we know of.

## What stays as it is

- The rules for patches (`2026-12-27-nisse-wine-design.md`): own probes against Windows, public documentation, reviewed free sources; nothing from inside Microsoft's files.
- One switch turns it off for a program (`nisse-win-run` sets it): the new interfaces and the swap chain are then refused as they are today, so a program that was better off with its fallback keeps it. Office, Teams and the new Outlook are checked from nothing after
  part 2 and part 5: nothing may be worse than before.
- Everything stays on hold with nisse's Wine until Bert has signed in to Outlook and used it.

## What can go wrong

- **A page that worked with the fallback now goes the new way and is worse.** That is why the switch exists, and why the checks come early.
- **Two copies more for each picture** before part 6, felt most without a graphics card. If it is too slow there, those computers keep the fallback.
- **Video that is protected** (films with copy protection) stays out: it is drawn only with a license of its own, and nisse gets around no such check.

## Other ways that were looked at

- **Tell Chromium not to use it** (`--disable-direct-composition`, or even `--disable-gpu`, by Microsoft's policy key). Tried with Power BI on 2026-12-30: no difference, this version of the page
  part always wants a swap chain for composition. And it would help nothing that is not Chromium.
- **Let KDE's window manager put the pictures together.** The right thing one day, with Wine's Wayland driver: every picture its own surface, no copies. Today Wine runs through Xwayland, which
  cannot do that. Parts 1 to 5 stay useful for it.
