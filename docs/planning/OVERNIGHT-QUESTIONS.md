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
- N-901o (3a, the long black screen before the Plymouth comet on first boot): this needs a trace from the real machine. When you next boot an installed nisse, please run
  `journalctl -b -k --no-pager | head -80` and `systemd-analyze` and `systemd-analyze critical-chain plymouth-start.service` and tell me the output (or save it to a file on the desktop).
  What I can do without it: nothing measurable in QEMU (its graphics start at once). Recommended: you send the trace; meanwhile I check that the initramfs carries the
  Plymouth theme and the graphics drivers (so the splash is not waiting for the real driver to load late).
- N-901o (3k, the KDE icon coming back as the launcher button after the reboot): the layout now sets the icon itself where it makes the launcher, so a fresh profile is right.
  If it happens again on a profile that already exists, tell me; then the cause is something that rewrites the panel at restart, and I need `~/.config/plasma-org.kde.plasma.desktop-appletsrc`.
- N-901s (dual boot on RN-LAPTOP): Bert may test there beside its Windows. Questions before building, with defaults: (1) what the third menu entry ("the other menu") opens: default = a submenu holding the snapshot entries, the recovery entry and firmware setup; (2) which entry is the default and the wait: default = nisse, 5 seconds; (3) the laptop's disk: how much free space is there to shrink Windows into, and is BitLocker on (it blocks shrinking and may ask for the recovery key after a boot change)? Default = he checks BitLocker before the install.

## 2026-12-24 (N-940g): the shell's buttons and the password confirmation

`tests/confirm.rs` (every person-only method asks for the password) had been failing since N-940: Change This (ChangeSection, KeepChange, UndoChange) and the cloud-reading answer (SetCloudWatching) are person-only by the cgroup check only. I listed those four in the test as the shell's own buttons, with the reason, so the suite is green again. Question: should any of them ask for the password too? Default used: no (a prompt on every Keep? press would make Change This unusable; the AI cannot call them; what they can do is bounded). The one worth a second look is SetCloudWatching, a one-time privacy answer.

## 2026-12-24 (N-910b): where the Surface kernel comes from

The plan was to copy linux-surface's packages into nisse's own repository. Default used instead: a Surface installs them from linux-surface's own repository, with that project's key pinned, so nothing signed by anybody else is taken. Copies of a GPL kernel oblige nisse to host its full source as well (about 150 MB each time), and they would get security fixes later than the project's own users do. The cost: a Surface depends on that project's server being up when it is installed and updated. `tools/rpm/mirror-surface.sh` can still make the copy if that ever changes. Say so if you want the copy after all.

## 2026-12-29 (N-927p): two questions from the work on the Windows programs

- **The notice when a Windows program stops.** Your sentence of 2026-12-22 speaks of online games and anti-cheat, and it now also appears for QuickBooks, Affinity or an installer. Proposal: say it only when the program's own folder has an anti-cheat system in it, and otherwise "The program stopped with an error. Ask the AI to find out why." Default used until you answer: your sentence stays.
- **A patch that Wine did not take.** G Hub needs "wait completion packets". A Wine developer wrote them (merge request 6911, about 1,700 lines, for programs made with React Native), and the request was closed in August without being merged. Your rules allow patches from newer Wine, from the o365-wine project, or of our own; this is none of them. Options: allow drafts by Wine's own developers after the same review, or I write our own from Microsoft's documentation. ANSWERED (Bert, 2026-12-29, to the evening's report: "When in doubt, go ahead and include something. It might be helpful in a future app."): taken as yes for drafts by Wine's own developers, after the same review.

## 2027-01-01 (N-927t): one question from step 1 of the toolkit

- **iCUE opens, but may not reach a device.** Its drivers are made for the Windows kernel, so macros do not work, and whether it can set the lights of a real keyboard or fan is not known: no Corsair device was on the test machine. Your plan says that you decide whether the toolkit is still worth it if iCUE cannot work without its driver. Default used until you answer: go on, because the toolkit also serves other new Windows programs.
