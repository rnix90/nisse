# The Mini PC

The first real machine for nisse (ledger N-901). This file holds the model and its parts only: no serial numbers and no
network addresses. Facts come from Bert (2026-12-21) unless marked otherwise; N-901b records the readiness decision and the USB steps below.

## What It Is

- Salvaged point-of-sale (POS) units, bought as a lot. Bert has several, and they are identical. nisse goes on one of
  them; which one is Bert's pick at N-901c.
- No make or model on the units, so none is recorded. Bert called the CPU an Intel x86 embedded-tier processor of the
  Atom class; the BIOS screen later named it (see the table).
- Bert chose not to be asked for more detail ("is this really so important?"): what is still unknown is read from the
  machine itself, not from him.

## Known Facts

| Part | Fact | Source |
|------|------|--------|
| CPU | Intel Celeron N2930, 4 cores at 1.83 GHz (Bay Trail-M, Silvermont, the Atom core of 2014: SSE4.2, no AVX) | the BIOS screen |
| Screen | 1024 x 600: under the 1080 AI Native needs, so it shows the Traditional Desktop and says why (N-940j) | Bert, 2026-12-21 and 2026-12-26 |
| Memory | 4096 MB DDR3L at 1333 MHz | the BIOS screen |
| Firmware | American Megatrends Aptio Setup Utility 2.17.1249, BIOS version M05_NU91-SE dated 2017-09-22, with a TXE firmware (01.01.04.1145) | the BIOS screen |
| Disk | mSATA SSD, size not recorded | Bert |
| Firmware | UEFI | Bert |
| 64-bit | Probably, because a unit ran 64-bit software (an inference, to be confirmed by `lscpu`) | Bert's notes |
| Network | Intel 82574L Gigabit Ethernet (at least two ports on a unit used as a router) | the BIOS screen, Bert's notes |
| Disk | Kingston UV500 series SSD (SUV500; size not shown) holding OpenWRT on the unit used so far | the BIOS screen |
| Secure Boot and TPM | Neither has a setting in this BIOS (the Security tab has passwords only); a TPM 2.0 is unlikely | the BIOS screen |
| Setup options | CSM Configuration exists; Advanced has OS Selection set to Android (the option to try if devices or graphics misbehave); Fast Boot is off | the BIOS screen |

## Still Unknown

These are read in the live session on the unit (`lscpu`, `lspci`, `lsblk`, DMI strings), not asked of Bert:

- The CPU's graphics (Bay Trail uses Intel's i915 driver) and what `lscpu` reports.
- The SSD size.
- The Wi-Fi chip's name (the card works in the live session, Bert 2026-12-21), and how the screen connects.

## Readiness (N-901b)

Bert decided on 2026-12-21 that this is a normal PC and gets no readiness spikes: the memory, CPU, graphics, small-disk
and generic-profile checks are dropped, and any problem shows in the unit's own live session at N-901c, where each
failure becomes a lettered task. The two risks to watch there:

- 4 GB of memory is small for a live session with the installer and Claude Code in it. If Claude Code does not install
  in the live session, install nisse first and sign in afterwards.
- An Atom-class CPU may lack instruction sets the Rust and Qt builds expect. A program that dies at start is the sign.

What was checked: the ISO is a hybrid image. Its first sector carries the boot signature (55 AA) with a GPT protective
partition, it has a GPT header, and it has an ISO 9660 volume. That was read from the file's headers; it has not been booted
from a USB drive.

## Writing The ISO To A USB Stick On Windows

You need a USB stick of 8 GB or more. Everything on it is erased.

1. Take the newest ISO from `D:\nisse-build-vm\out` (5.9 GB; `nisse-live-1226.iso` on 2026-12-26; it follows the daily channel by itself).
2. Open Rufus, pick the stick under Device, then press Select and choose the ISO.
3. Leave Partition Scheme at GPT and Target System at UEFI (non CSM).
4. Press Start. When Rufus asks how to write the image, choose **Write in DD Image mode**, not ISO Image mode. A hybrid
   image written in ISO mode is rewritten file by file and may not boot.
5. Wait for the bar to read Ready, then eject the stick.

balenaEtcher is an alternative: it always writes the image as it is, so it has no mode to choose.

To boot the unit: plug the stick in, power on, and open the one-time boot menu with the key the unit shows at power-on
(commonly F11, F12, Esc or Del). Pick the stick's UEFI entry. If the unit still starts the disk it had before, open the Boot tab in setup (this BIOS lists legacy disks and UEFI entries together) and set the stick's `UEFI: USB DISK 3.0` entry as Boot Option #1, then F4 to save. This BIOS has no Secure Boot switch.

If nisse starts but the screen stays black, restart and, at nisse's boot menu, open More Ways to Start and pick Start nisse in
Basic Graphics Mode (it adds `nomodeset`). An installed system has no such entry yet: press E at the menu and add
`nomodeset` to the line that starts with `linux`. Ledger N-901d makes this automatic.

## First Install (N-901c, 2026-12-21)

Bert installed the 2026-12-10 ISO from a USB stick: full disk, no encryption, Wi-Fi connected at first boot, with Google Chrome and
Steam picked on the Options page. The unit's first start from the stick needed one setting: the Kingston SSD was Boot Option #1
(a legacy entry), ahead of the stick's `UEFI: USB DISK 3.0` entry, so the stick was moved to #1. No black screen came up, so
`nomodeset` was not needed. The desktop, Wi-Fi, Bluetooth, Chrome and the AI panel on the Max account all worked, and Bert's
verdict was "it's feeling great". Not taken: install timings, and the unit's remaining unknowns above (the SSD size, the Wi-Fi
chip's name, how the screen connects). His findings became ledger tasks N-901d to N-901l, N-409b, N-415c and N-515h.
