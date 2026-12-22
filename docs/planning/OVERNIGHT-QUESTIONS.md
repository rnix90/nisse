# Open questions for Bert

Answered 2026-12-22 and recorded in the ledger: the signing key (N-904b), the repo host (N-905), the CLI research (N-921a), the local model (N-922),
the two experiences (N-924), Windows programs (N-926) and the Surface kernel order (N-909, N-910). Delete an entry here once it is answered and acted on.
Newest at the bottom.


## 1. ISO rebuild
Everything built since the 12-10 ISO is waiting on one rebuild (about 33 minutes) and then the install harness and the hand checks: N-901d to N-901m, N-415c, N-515h, the
Codex driver and fetch script (N-921c, N-921i), the local model (N-923), the Fedora notice (N-902a), Windows programs (N-927a to N-927g: Wine, Proton-GE, the launcher, the doctor,
the panel line) and the two experiences (N-925a to N-925e, N-925h: the choice, drive letters, Installed Programs, the AI's side). Every ISO check for these is already written in
`tests/iso/test_iso_contents.sh` and waits for the rebuild. Bert chose on 2026-12-22 to build the Surface kernel (N-910) BEFORE that rebuild. Say "rebuild" when you want it; I did not start one.

## 2. The Google provider (N-921d)
Found in N-921a: Google ended Gemini CLI for individual Google accounts on 2026-06-18 and replaced it with Antigravity CLI (`agy`, not open source). Gemini
CLI still works with a paid Gemini API key (and for enterprise licences); `agy` signs in with a Google account but Google's own forums disagree on whether
another program may launch `agy -p` on a person's account. What is the Google entry on the setup page? Recommended: "Google" works through Gemini CLI with a
Gemini API key now (the key box of N-921f's kind), and the account sign-in through `agy` is added only after the current terms page says plainly that it is
allowed. Default meanwhile: N-921d not started; the other drivers go ahead.

## 3. Providers with only an OpenAI-style API (N-921f)
Other API Key reaches a company through Claude Code, which needs the company to publish an Anthropic-compatible address (DeepSeek and DeepInfra do). A
company with only an OpenAI-style API would need a translating gateway on the computer. Do you want a gateway shipped for those? Recommended: no, not in
this build: the list of providers that publish an Anthropic address is already long, and a gateway is one more program to patch and to trust with the
person's key. Default meanwhile: no gateway; the key box says the company must publish an Anthropic-compatible address.

## 4. Windows-style paths in titles and bars (N-925f)
KDE has no setting for how a path is written, so showing `C:\Users\you\Documents` in Dolphin's title and location bar and in file dialogs means
patching Dolphin and `kf6-kio` and rebuilding them for every Fedora update. Choices: (A) patch both, (B) only the places and labels (drive letters in
the sidebar and in dialogs, This PC), titles and bars keep real paths, (C) a KWin script that rewrites window titles (the location bar is not a
title, so it only half works). Recommended: B in the first build; A for Dolphin alone only if you still want it after seeing B. Default meanwhile: B.

## 5. What the local model may do offline (N-923d)
Measured: full Claude Code (its tools and prompt) needs at least 4096 prompt tokens before the first word, 94 seconds on fast cores and minutes on an Atom, and the
memory for its context does not fit 4 GB; a chat-only Claude Code answers in seconds. So offline, the local model can answer questions and describe pictures, but
it cannot run tools that change the machine. Is chat and pictures only acceptable offline? Recommended: yes, with the panel saying so in plain words. Default
meanwhile: chat and pictures only. This is what N-923d built: offline turns run chat only (no tools), and the chat says only "Working offline with the local
model."; whether it should also say it cannot change the computer is the open part.

## 6. Secure Boot for the Surface kernel (N-909, N-910b)
The linux-surface kernels are signed with their own self-signed certificate; Fedora's shim does not trust it, so Secure Boot needs a one-time interactive
enrollment (a reboot into the MOK manager and a password) either way. Which key do you want? (A) Enroll linux-surface's certificate and ship their kernels as they
are. (B) Re-sign the kernel with nisse's own key and enroll that: nisse controls the key and its replacement, at the cost of re-signing every kernel update
and holding a second signing key. Recommended: A for the first build (nothing to re-sign, one key less to guard), B only if you want nisse to own the chain
before the first public ISO. Default meanwhile: A is assumed, nothing is built on either. `docs/surface-kernel.md` has the facts.

## 7. Private network in first-start setup (N-928)
New add from you: first-start setup offers a mesh or zero-trust network such as WARP. Which services should it offer first? Recommended: Tailscale and Cloudflare
WARP / Zero Trust (the two most common), with the rest later; skippable and changeable in Settings. Default meanwhile: nothing is built; the design task N-928 waits for
the spike (what Fedora 44 and each vendor's repository allow on a public ISO).

## 8. Network drive mounts and the setup file (N-929, N-928)
New adds from you: network drive mounts with settings, and mesh networks, proxies and VPNs, all part of the setup ingestion file (the answers file that import and export use).
Which kinds of mount first? Recommended: SMB and NFS, with a mount that fails never blocking boot (mounted on first use). Default meanwhile: nothing is built;
N-928 and N-929 each wait for their spike. The secrets (server logins, VPN keys) would travel only in the encrypted part of an export, as the other secrets do.

## 9. Low-memory setup (N-930)
New add from you: the install makes swap or a RAM disk when it sees little memory. Fedora already gives every install a compressed-RAM swap (zram, up to 8 GB), so the
real question is whether a 4 GB computer running the local model needs a disk swap file too. Which memory counts as low? Recommended: under 6 GB, with zram only to
start and a swap file added only if the 4 GB measurements (N-923f) show it is needed, because swap on an SD card or eMMC wears it. Default meanwhile: nothing is built;
N-930 waits for the 4 GB measurements.

## 10. Grok Build driver (N-921e)
Grok installs and runs here, but I cannot see its real event stream: signed out it only prints an error, and with `XAI_API_KEY` set it still said "Not signed in" in
headless mode, so there is no way to point it at a stand-in model server as I did for Codex. A driver written from the vendor's docs alone would be guesswork that no
test can check. Options: (a) one plain web search and read of xAI's headless-mode page to take the event shapes from their docs, flagged "from the docs, never seen
running" (recommended; a few cents of search, and the same state Codex was in before the stand-in); (b) wait until you have a Grok account to sign the VM in once and
I capture a real turn; (c) drop Grok Build. Default meanwhile: N-921e waits.

## 12. Saying "Fedora 44" and the compatibility names (N-902)
Your summary of Fedora's trademark page settled most of N-902 (README, kiwi and release descriptions now say "built from modified Fedora Materials" with the not-supported
notice and the attribution line). Two points it does not settle: (a) may nisse still name the base version, "built from Fedora 44 packages", since the summary only
allows the Fedora mark for a derived work through the Fedora Remix marks; (b) are the compatibility names (`/etc/fedora-release`, `ID_LIKE=fedora`) fine. The summary's
own advice for anything it does not cover is to ask the Fedora Council. Recommended: keep (b) as they are, name the base version only inside the notice sentence,
and ask the Council once before the public ISO (a short email you send). Default meanwhile: no "Fedora 44" outside the notice, names kept.

## 13. May the Steam Runtime image go on the ISO (N-927a)
The ISO carries Valve's Steam Linux Runtime 4 (679 MB installed) so the first Windows program needs no internet; you chose Proton-GE on the ISO, and Proton needs this image.
I could not find Valve's redistribution terms for the image (it is a Debian-based set of free-software packages that Valve serves publicly, and umu-launcher downloads it for
each person; shipping it ourselves is redistribution). Options: (a) ship it and have the license manifest list it (recommended: the contents are free software and
it is the same file Valve serves to everyone); (b) ship nothing and let umu download it for each person on first use (first Windows program needs the internet, and
`UMU_RUNTIME_UPDATE` stays on); (c) ask Valve. Default meanwhile: shipped, flagged "NOT READ" in the package, and nothing public until you decide.

## 14. The list of what cannot work on Linux (N-927f)
The launcher now refuses a Windows program with a plain sentence when its folder holds a known marker (a file or folder name of a protection that cannot run here), and explains a
failure when the marker is only "may not work". The list that fills it is empty: which anti-cheat and copy-protection systems really cannot run on Linux changes with the
vendors, and I will not write it from memory. May I read the maintained public list for it (areweanticheatyet.com and Proton's own notes) with one plain web search and fetch
and write what they say, each entry with its source and date? Recommended: yes. Default meanwhile: the list stays empty, so nothing is refused and nothing is claimed.

## 15. What Installed Programs may remove (N-925c, N-925h)
Installed Programs lets a person remove only what they installed AFTER nisse was put on the computer; everything that came with nisse (Kate, Konsole, the whole desktop) stays, with the
sentence "This came with nisse, so it stays." That is the safe rule: removing a desktop package can take the desktop with it. The cost is that a person who does not want Kate cannot
remove it from there. May a person remove the apps that came with nisse (not the desktop itself and not nisse's own parts)? Recommended: no for now. Default meanwhile: what came with nisse stays.

## 16. FYI, nothing to answer
- N-921i: Codex's installer checks the download against the release's published SHA-256; Grok's installer (`x.ai/cli/install.sh`, read in full) checks nothing but the
  HTTPS connection. nisse runs it as is, as it runs Claude Code's. If you want a stricter rule (for example Grok only after a hash comparison we pin ourselves), say so.
- N-922: please run `lscpu | head -20` on the mini PC and give me the model name and flags (or say which mini PC it is): every speed in `docs/local-model.md` is from a
  desktop-class core and the Atom number is a guess until then.
- N-906 (mock chroot) was proven for the panel only; the cargo packages through mock were not tried (they need the network inside the chroot).
- Guards: three N-515h card strings were already failing the headline and sentence guards at HEAD; fixed with listed reasons.
- Cursor was researched for N-920 and then dropped (Grok Build replaced it); the notes are kept in `docs/providers.md`.
- N-922: the Eye and the model files inside the base image were chosen against my recommendations; the spike will report the ISO growth and whether a 4 GB
  machine can run a vision model, and Bert decides again if the numbers are bad.
- N-910a: I pinned the linux-surface signing key by the fingerprint of the file their repository serves (87DE FA4A B94A 99A4 C8C3 1125 56C4 64BA AC42 1453). Compare it with their project page when you can; it is the only trust anchor for the mirrored kernel.
- N-921f: DeepSeek's documentation names its models differently on different pages, so the DeepSeek button fills the address and the person types the model.
- N-926: Proton-GE on the ISO was chosen against my recommendation; the license manifest of N-918 has to cover it.
