# Why the mini PC showed a plain text menu (N-901h research, 2026-12-21)

Facts from Bert: the unit is a salvaged POS mini PC (Celeron N2930, Bay Trail), the panel is 1024 x 600, it boots UEFI. On it the live ISO's GRUB menu
was plain white-on-black text, and an installed start showed only GRUB's "Booting nisse" line with a cursor and no splash.

## What was tested (QEMU, the 2026-12-10 ISO with the current menu template; `tools/vm/grub_boot.sh`)

| Case | Result |
|---|---|
| UEFI, 1024 x 600 (the mode forced) | the themed menu draws (after the N-901h compact layout: nothing overlaps) |
| 32-bit UEFI firmware (`--efi32`, edk2-i386; Bay Trail boxes often have one) | the themed menu draws, so the ISO's 32-bit GRUB is not the cause |
| Secure Boot ON (`--secboot`, Fedora's edk2-ovmf with Microsoft keys) | the theme draws but with the wrong fonts: see below |

So the panel size, a 32-bit firmware and Secure Boot do not by themselves give a plain text menu. GRUB's gfxterm also always adds `auto` to its mode
list (boot-art.md, N-502b), so an unlisted size cannot make it fail either.

## Found: Secure Boot refuses every font (a real defect, filed as N-901m)

With Secure Boot on, Fedora's signed GRUB 2.12 will not load a font file: `loadfont` prints `error: ../../grub-core/kern/efi/sb.c:
shim_lock_verifier_init:179:prohibited by secure boot policy.` and `lsfonts` lists nothing (pictures: `docs/screenshots/n901h-grub-secureboot-*.png`). The
theme's own picture files still load, so the menu draws, but its text falls back to GRUB's small built-in font and the padding that centers each title
(computed from Nunito's widths) puts the titles off-center. This matches a Debian installer bug (#1034535: text menu with Secure Boot on, "prohibited by
secure boot policy", loadfont failing). It would hit every Secure Boot machine and is untested on the unit's Secure Boot state.

### Fixed (N-901m, 2026-12-21)

The live menu now tries `loadfont` on the first Nunito file; when GRUB refuses it, `nisse_sb` is set and every title uses a second padding worked out for GRUB's own
fixed 8 px font (`tools/art/grub_theme.py`: `fallback_pad_count`). The installed menu does the same at write time: `nisse-boot-pad` (a helper in nisse-boot 0.1-8) reads
`/sys/firmware/efi/efivars/SecureBoot-*` and gives the Secure Boot count to `nisse-boot menu` (the BootLoaderSpec rows) and to the three grub.d snippets. Picture, a
Secure Boot QEMU run of the live menu with the fonts refused: `docs/screenshots/n901m-grub-secureboot-centered.png` (all four titles on the center line). Known edge: the
installed menu is written when grub.cfg is made, so turning Secure Boot off or on in the firmware later keeps the old padding until the next menu refresh (a kernel update
or `nisse-boot menu`). Not proven: the installed menu under Secure Boot (needs an installed disk), and the unit's own Secure Boot state.

## Not found: why this unit showed plain text

Left candidates, none confirmed (no source matches Bay Trail plus GRUB gfxterm exactly):
- This firmware's graphics output: gfxterm failed to start (GRUB then stays on the firmware's text console: white on black, "Booting nisse" as plain
  text). Reports exist of gfxterm failing on part of the UEFI firmware (a black or text menu), usually fixed by forcing the text menu.
- A 32-bit firmware with a 64-bit kernel (mixed mode): Bay Trail units often are; the Fedora kernel supports it, but a 2024 kernel list thread reports
  mixed-mode boots on Bay Trail hanging or rebooting from v6.2 on, and splash problems (Plymouth falling back to text) follow if the kernel gets no
  framebuffer or the GPU driver is late.
- The unit's own Secure Boot state (not read).

## What is needed from the unit (Bert, when convenient)

At the live menu press `c`, then run these and photograph the screen: `echo $grub_cpu` (i386 means a 32-bit firmware), `videoinfo` (the modes the
firmware offers; an error here is the answer), and `echo $grub_platform`. In a live session: `cat /sys/firmware/efi/fw_platform_size` (32 or 64) and
`mokutil --sb-state` (Secure Boot on or off). For the missing splash: `journalctl -b -u plymouth-start` and `ls /sys/class/drm` after an installed start.

Sources read: Debian bug 1034535 (debian-boot list, April 2023); Red Hat bug 1118949 (32-bit UEFI needs CONFIG_EFI_MIXED); the kernel list thread
"x86_64 32-bit EFI mixed mode boot broken" (March 2024); Hans de Goede's notes on i915 fastboot and Bay Trail; Ubuntu bug 1711452 (text video mode on UEFI).
