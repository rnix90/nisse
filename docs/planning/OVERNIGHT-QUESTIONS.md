# Overnight questions (Bert delegated a batch, 2026-12-21)

Bert is asleep: nothing below was asked in a prompt. Each question says what was done meanwhile (the safe default) so it can be changed.
Answer them one at a time when back; delete an entry once it is answered and acted on. Newest at the bottom.


## 1. Signing key (N-904b)
N-903 says the build host holds the package signing key, passphrase-protected, with one offline copy kept by you. The signing tool and its proof are built
(throwaway key only). I did NOT make the real key: the passphrase is yours.
- Make it now on the build VM (you type the passphrase), or wait until the release path (N-905) is closer? Default meanwhile: no real key, repo files unchanged
  (`gpgcheck=0`, disabled).
- For unattended release builds the passphrase must be readable by the signing step (`NISSE_SIGN_PASSFILE`, a file outside the repository on the build host). Is
  that acceptable, or do you want to unlock it by hand for each release (more work, safer)?

## 2. Repo host (N-905, N-904b)
`nisse-stable.repo` and `nisse-daily.repo` still say `REPO_HOST_TBD`. GitHub Pages or GitHub Releases (the roadmap says "verify size and rate limits")? Default
meanwhile: nothing published, nothing outward-facing done.

## 3. Provider drivers: may I research the CLIs' headless modes? (N-921a)
Needs plain web search again (how `codex`, `gemini` and `grok` run without a terminal; the items `docs/providers.md` marks UNVERIFIED), then a stand-in run of
each CLI in the build VM. Recommended: yes, same limits as N-920's spike (plain search, no paid tools). Default meanwhile: not started; N-921b to N-921h wait.

## 4. A local model on every install (N-922). Five decisions, one at a time; none started
My recommended answers, so each can be a one-word reply:
1. The model: a small instruct model of about 1 to 3 billion parameters (fits 4 GB with the OS), with a license that allows redistribution on a public ISO
   (Apache-2.0 or MIT preferred; read the license before choosing). I would pick candidates in the spike, not now.
2. The Ollama build: keep the GPU parts as the optional fetch they are today and bake in a CPU-only build (from source or Fedora's package if one exists),
   because the official build carries NVIDIA's proprietary libraries and cannot ride on a public ISO.
3. Its job: the offline fallback for chat only. The Eye (vision) stays the optional fetch; the 4 GB machine is measured first.
4. Size: the model sits in its own RPM that the installer copies (so the live ISO could stay smaller if wanted). Cost to be measured: ISO +1 to +2 GB.
5. Routing: no internet steps DOWN to the local model, and the panel says so once in plain words ("Working offline with the local model.").
Spike (measured in QEMU at 4 GB, no web needed once the candidate list is chosen) follows your answers.

## 5. Two experiences, Windows-like and Unix-like (N-924). Five decisions; none started
Recommended starting points:
1. Scope of "feels like Windows": Start with the visible, safe ones: drive letters and "This PC" in the file manager and file dialogs, the Win key, the standard
   folders, an "Installed Programs" list with Uninstall, and a taskbar-and-start layout. Leave Control Panel wording and Windows-style paths in titles for a
   later pass.
2. Drive letters are a view only: C: is the system disk, then one letter per disk in order, remembered across restarts; the real mount points and the btrfs
   layout do not change; /etc and /usr are hidden in this view.
3. Chosen in the installer (changeable in Settings), kept per user, so two people on one computer can differ.
4. Names: "Windows-like Experience" and "Unix-like Experience" (the Linux word is dropped from the second; say if you want it kept).
5. The AI always knows the real paths and says which it means ("C:\Users\you\Documents, which is /home/you/Documents") in the Windows-like one.
Spike: what KDE already offers for each item (Plasma layouts, Dolphin places, a drive-letter view), read from the packages in the build VM.

## 6. Windows programs just work (N-926). Five decisions; none started
Recommended: (1) Wine from Fedora plus Proton-GE for games outside Steam, DXVK and VKD3D; one runner per program chosen by a rule and by what worked last time.
(2) A double-click on a .exe or .msi just runs; one prefix per program; a "last worked" record per program kept on the computer. (3) The compatibility
doctor: fixes in a fixed list (runtime libraries, DLL overrides, another runner, environment), automatic inside the program's own prefix as the person, never root;
anything outside the prefix asks first. (4) Launch logs go to a cloud AI only after the same notice as N-920's, and the Local Model (N-922) handles the
common fixes offline. (5) The panel says plainly what cannot work (kernel-level anti-cheat, some DRM).
Spike needs web research on current Wine/Proton packaging for Fedora: needs your yes.

## 7. Secure Boot with the nisse key (N-909)
Depends on a patched (Surface) kernel that does not exist yet (N-910), so it cannot be proven now. I left it. Do you want N-910 (building the linux-surface
kernel) before the next ISO rebuild, or after the Surface Go is in your hands (N-911)?

## 8. ISO rebuild
Everything built since the 12-10 ISO (N-901d to N-901m, N-415c, N-515h, N-920 docs) is waiting on one rebuild (about 33 minutes) and then the install harness and
the hand checks. Say "rebuild" when you want it; I did not start one.

## 9. FYI, nothing to answer
- N-906 (mock chroot) was proven for the panel only; the cargo packages through mock were not tried (they need the network inside the chroot).
- Guards: three N-515h card strings were already failing the headline and sentence guards at HEAD; fixed with listed reasons.
- Cursor was researched for N-920 and then dropped (Grok Build replaced it); the notes are kept in `docs/providers.md`.
