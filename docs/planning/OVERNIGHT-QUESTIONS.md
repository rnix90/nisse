# Open questions for Bert

Answered 2026-12-22 and recorded in the ledger (each entry of this file was deleted once acted on): the signing key (N-904b), the repo host (N-905), the CLI research (N-921a),
the local model (N-922), the two experiences (N-924), Windows programs (N-926), the Surface kernel order (N-909, N-910), and the whole first list: the rebuild waits until the
questions are done, Antigravity as the Google entry, a gateway for OpenAI-style providers, Dolphin and kf6-kio patched for Windows-style paths, offline chat only with tools for
a better chosen local model, linux-surface's own certificate for Secure Boot, the first private networks, SMB and NFS mounts, a swap file under 6 GB, the Grok docs read, no
"Fedora 44" outside the notice, no Steam Runtime on the ISO, the anti-cheat lists read, and no removal of what came with nisse.
Newest at the bottom.


## 1. The anti-cheat list has no way to be filled (N-927f)
You said yes to reading the maintained lists. I read areweanticheatyet.com and GamingOnLinux's anti-cheat pages (`docs/windows-compat.md` has what they say). They give a status
per game, and vendor-wide only for two protections that are Broken for every game on the list (EA Javelin and RICOCHET); neither names the files a protection puts in a
game's folder, which is what the refusal matches on, and I will not write file names from memory. Options: (a) leave the list empty and instead tell the person, when a Windows
program fails, that anti-cheat games are unreliable on Linux and link the status page (no claim about any one game); (b) you or I read each vendor's own pages later for the
marker names; (c) match on a game's Steam id against the list's data (needs the game to be a Steam one). Recommended: (a) now. Default meanwhile: the list stays empty.

## 2. Antigravity has no guard the person cannot remove (N-921d)
Google gives no system-wide settings file, and a person's own hooks fail open, so the nisse guard (the asks before deleting, overwriting and sending) can be removed by the
person on Antigravity, unlike on Claude Code, Codex and Grok Build. The daemon puts it back before every turn, and the setup page (N-921g) will say so before the person picks it.
Is that acceptable, or should Antigravity be offered only with Supervised turns (the CLI's own sandbox on, nothing outside the workspace)? Recommended: offer it, say so plainly,
and run it sandboxed unless the person set Autonomous. Default meanwhile: as built (sandbox only when supervised; the setup page says it).

## 3. FYI, nothing to answer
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
