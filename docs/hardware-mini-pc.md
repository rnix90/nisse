# The Mini PC

The first real machine for nisse (ledger N-901). This file holds the model and its parts only: no serial numbers and no
network addresses. Facts come from Bert (2026-12-21) unless marked otherwise; N-901b adds its spike results at the end.

## What It Is

- Salvaged point-of-sale (POS) units, bought as a lot. Bert has several, and they are identical. nisse goes on one of
  them; which one is Bert's pick at N-901c.
- No make or model on the units, so none is recorded. Bert called the CPU an Intel x86 embedded-tier processor of the
  Atom class; the exact part is not known yet.
- Bert chose not to be asked for more detail ("is this really so important?"): what is still unknown is read from the
  machine itself, not from him.

## Known Facts

| Part | Fact | Source |
|------|------|--------|
| CPU | Intel x86, embedded tier (Atom class), exact part unknown | Bert |
| Memory | 4 GB | Bert |
| Disk | mSATA SSD, size not recorded | Bert |
| Firmware | UEFI | Bert |
| 64-bit | Probably, because a unit ran 64-bit software (an inference, to be confirmed by `lscpu`) | Bert's notes |
| Network | At least two Ethernet ports | Bert's notes |

## Still Unknown

These are read in the live session on the unit (`lscpu`, `lspci`, `lsblk`, DMI strings), not asked of Bert:

- The exact CPU, its instruction level and its graphics.
- The SSD size.
- Whether Secure Boot can be switched off.
- The Wi-Fi chip, if any, and the Ethernet chips.
- A TPM 2.0 (needed for N-518e), and how the screen connects.

## Risks To Check In N-901b

- 4 GB of memory is small for a live session with the installer and Claude Code in it. This is the first spike
  (the `live_claude_check.py --mem` run at 4 GB).
- An Atom-class CPU may lack instruction sets the Rust and Qt builds expect. Try QEMU with the nearest CPU model.
- The ISO must boot from a USB stick, and the steps to write it on Windows must be written down.
