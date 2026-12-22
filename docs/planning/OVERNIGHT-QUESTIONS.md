# Open questions for Bert

Answered 2026-12-22 and recorded in the ledger (each entry of this file was deleted once acted on): the signing key (N-904b), the repo host (N-905), the CLI research (N-921a),
the local model (N-922), the two experiences (N-924), Windows programs (N-926), the Surface kernel order (N-909, N-910), and the whole first list: the rebuild waits until the
questions are done, Antigravity as the Google entry, a gateway for OpenAI-style providers, Dolphin and kf6-kio patched for Windows-style paths, offline chat only with tools for
a better chosen local model, linux-surface's own certificate for Secure Boot, the first private networks, SMB and NFS mounts, a swap file under 6 GB, the Grok docs read, no
"Fedora 44" outside the notice, no Steam Runtime on the ISO, the anti-cheat lists read, and no removal of what came with nisse; then the anti-cheat list stays empty with one general sentence on a failed Windows program instead, and Antigravity is offered with a plain notice on the setup page and sandboxed unless the person set Autonomous.
Newest at the bottom.


## 1. FYI, nothing to answer
- N-921i: Codex's installer checks the download against the release's published SHA-256; Grok's installer (`x.ai/cli/install.sh`, read in full) checks nothing but the
  HTTPS connection. nisse runs it as is, as it runs Claude Code's. If you want a stricter rule (for example Grok only after a hash comparison we pin ourselves), say so.
- N-922: please run `lscpu | head -20` on the mini PC and give me the model name and flags (or say which mini PC it is): every speed in `docs/local-model.md` is from a
  desktop-class core and the Atom number is a guess until then.
- N-906 (mock chroot) was proven for the panel only; the cargo packages through mock were not tried (they need the network inside the chroot).
- Cursor was researched for N-920 and then dropped (Grok Build replaced it); the notes are kept in `docs/providers.md`.
- N-922: the Eye and the model files inside the base image were chosen against my recommendations; the spike will report the ISO growth and whether a 4 GB
  machine can run a vision model, and Bert decides again if the numbers are bad.
- N-910a: I pinned the linux-surface signing key by the fingerprint of the file their repository serves (87DE FA4A B94A 99A4 C8C3 1125 56C4 64BA AC42 1453). Compare it with their project page when you can; it is the only trust anchor for the mirrored kernel.
- N-921f: DeepSeek's documentation names its models differently on different pages, so the DeepSeek button fills the address and the person types the model.
- N-926: Proton-GE on the ISO was chosen against my recommendation; the license manifest of N-918 has to cover it. With the Steam Runtime off the ISO the image is about 680 MB smaller.
- N-921j: the gateway was chosen against my recommendation. The candidates found: claude-code-router (MIT, Node 22 or newer, listens on loopback by default), LiteLLM (Python; its
  license split and Fedora packaging NOT confirmed) and Bifrost (Apache-2.0, Go); Anthropic's own docs say they do not support routing Claude Code to non-Claude models through a gateway.
  The spike (N-921j) compares them and comes back with a recommendation before building.

## 2. N-940, the AI Native shell: five questions to answer before the spike (none blocks it; defaults given)
Bert's brief is in `docs/planning/ai-native-shell-brief.md`. It starts after the current build and flash.
1. What is "the KDE fork"? Recommended default: do NOT fork Plasma at first. Build the three-column shell as a new Qt/QML shell on KWin (a layer-shell surface that replaces the desktop and panel), keep Plasma
   installed for Traditional Desktop, and fork only a specific piece if the spike shows we must. A Plasma fork means rebuilding and re-patching it for every Fedora update, the cost already met with the two Dolphin patches (N-925m).
2. How do the modes and the two experiences (Windows-like, Unix-like) combine? Recommended default: they are independent. The mode picks the shell; the experience still picks paths, drive letters and wording, so Traditional Desktop can be either.
3. Handheld: Steam is proprietary and not in Fedora's repositories. Recommended default: install it from RPM Fusion or Valve's own package on first use (as with Claude Code), start it in a gamescope session (the SteamOS way), and switch back to the shell when Big Picture exits.
4. Messages and calendars in the Actions column: which accounts first? Recommended default: IMAP and CalDAV through the KDE PIM stack the image already has, and Microsoft Teams and Slack as the first team apps, each behind a "connect" step; nothing is read before the person connects it.
5. "Change This": recommended default: each widget is a small QML file in the person's own folder, the AI edits a copy, the shell shows it live, Keep? Yes saves it and Keep? No restores the old file (no snapshot needed), every edit goes through the guard and the audit like any other change, and the three columns' own code is never editable this way.
