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
- N-901p (approvals): on the first real install an approval came up on the first chat message although the mode was autonomous. The rules that need an OK even
  in autonomous mode are deleting data, overwriting outside the working folder, outbound actions, spending, protected nisse parts and secrets (`nisse-guard`).
  What did you type in that first message, and do you remember what the approval said? Without that, I can only make sure the chat now says it needs an OK and
  where to answer (built: the banner with a Review button). My guess is that the first message made the AI run a command the guard counts as outbound (a download
  that posts, or installing something). Recommended: tell me the message; I then check that command against the guard rules.
