# The Surface kernel in the nisse repo (N-909 and N-910, first part, 2026-12-22)

Bert chose (2026-12-22) to have the Surface kernel (N-910) ready before the next ISO rebuild; the hardware proof still waits for the Surface Go (N-911).
These are the facts from the build VM (Fedora 44, plain `dnf` and `rpm`, no display) and what was built.

## What the linux-surface project publishes for Fedora 44 (read 2026-12-22)

The repository `https://pkg.surfacelinux.com/fedora/f44/` (the project's own, GPG-signed packages; key fingerprint
`87DE FA4A B94A 99A4 C8C3 1125 56C4 64BA AC42 1453`, created 2020-01-20) has, newest first:

| Package | Version | Size | What it is for |
|---|---|---|---|
| `kernel-surface`, `-core`, `-modules`, `-modules-core`, `-modules-extra`, `-modules-internal`, `-default-watchdog` | 7.3.10-1.surface.fc44 | about 140 MB together | the patched kernel (Fedora's own kernel in the build VM is 6.19.10) |
| `iptsd` | 3.1.2 | 0.6 MB | touch and pen input from Intel's touch processor (Surface Go and others) |
| `libwacom-surface` (and `-data`, `-utils`) | 2.20.0 | under 0.3 MB | the pen's description for the desktop |
| `surface-control`, `surface-dtx-daemon` | 0.5.1, 0.3.12 | 1.5 MB | performance modes, and the detachable keyboard's attach and detach |
| `surface-secureboot` | 20261018 | 14 KB | the signing certificate `surface.cer` and a message about enrolling it with `mokutil` |

Not in the repository (so NOT provided by it): a camera package (the Surface Go's camera needs the kernel's IPU3 driver and a patched libcamera; whether
the Fedora libcamera is enough is UNVERIFIED and needs the device), the on-screen keyboard (nisse already ships `plasma-keyboard`) and auto-rotation
(`iio-sensor-proxy`, shipped by Fedora; UNVERIFIED on the device).

## What was built: `tools/rpm/mirror-surface.sh` (N-910a)

`mirror-surface.sh list | fetch | verify DIR` copies the newest of each package above into a local repo (`out/surface-mirror`, with repodata) after
checking each against the linux-surface key. The key is kept in the repo (`tools/rpm/surface.asc`) and pinned by fingerprint; a key with another
fingerprint is refused before anything is downloaded. `tests/rpm/test_surface_mirror.sh` (passes in the build VM) proves the refusal, a fetch of two
packages, the metadata, the verify step and that a package altered in its payload fails verify. A full run fetched and verified 14 packages
(142 MB). The nisse repo signature (`tools/rpm/sign-repo.sh`) goes on top at publish time, so a person's dnf trusts the nisse key for them.

The fingerprint was taken from the project's published key file over https on 2026-12-22: it was NOT compared with a second source. Bert may compare it
with the project's page before the first release.

## What the kernel is signed with (checked)

The mirrored `vmlinuz` carries one signature, by a self-signed certificate `CN=linux-surface` (valid 2020-01-20 to 2030-01-17, SHA-256 fingerprint
`08:12:02:CF:3E:A3:05:19:04:6B:BB:9F:AF:5D:AF:E2:4C:3F:DF:56:B7:9A:FE:A6:27:78:F2:49:13:AB:6D:64`), the same certificate that `surface-secureboot` installs.
Fedora's shim does not trust it, so with Secure Boot on the kernel starts only after that certificate is enrolled as a Machine Owner Key (`mokutil
--import`, a reboot into the MOK manager, and a one-time password typed there). The enrollment is an interactive step that cannot be done silently.

## How nisse does it (N-910b, built 2026-12-24; path A chosen by the owner 2026-12-22)

linux-surface's own certificate is enrolled and its kernel is used as it is. Nothing is re-signed.

1. **During the install** nothing is asked: with Secure Boot on, `nisse-hwroute --installing` leaves the Surface part for later. Fedora's kernel starts meanwhile.
2. **At the first start** `nisse-hwroute` adds linux-surface's repository with its key pinned (`linux-surface.repo`, `surface.asc`), installs `surface-secureboot` and asks shim for
   the enrollment, with the project's own password, `surface`. The kernel is not installed yet: as the newest it would be the default, and the computer would not start it.
3. **At the login** a notice says what the blue screen will ask (Enroll MOK, Continue, Yes, the password, Reboot) and offers Restart Now. The blue screen waits for the person (`mokutil
   --timeout -1`; it would go away after ten seconds). It needs a keyboard.
4. **After that restart** the certificate is there, the kernel and the touch and pen packages are installed, and the notice says that one more restart uses them. A person who let the
   blue screen go by is asked again.

With Secure Boot off, steps 2 to 4 are one: the packages are installed at the first start. Turning Secure Boot on later then needs the certificate:
`sudo dnf install surface-secureboot`, and a restart.

**The packages come from linux-surface's repository, not from a copy in nisse's.** The mirror tool stays for tests and as a way out if the project ever stops. Two reasons: the kernel
is GPL, so who hands out copies has to hand out its full source too; and a copy would get the project's security fixes later than its own users do. dnf refuses packages signed with
any other key.

## Proven, and not (N-910c, N-910d)

`tools/vm/surface_secureboot.sh` (build VM, QEMU with Microsoft's keys, Fedora's signed shim and GRUB, the kernel as shipped): without the certificate GRUB refuses the kernel ("bad
shim signature"); with it `7.3.10-1.surface.fc44` starts and says itself that Secure Boot is on. The certificate is written into the firmware's variables there; the blue screen was
not seen.

| Part | What proves it | What only the Surface Go can show (N-911) |
|---|---|---|
| The kernel starts with Secure Boot on | the VM test above | the blue screen on its firmware, and the enrollment surviving a firmware update |
| The certificate before the kernel, asked again when missed | `hw/tests/test_route.py` with a stand-in `mokutil` | that the notice and the screen are understood |
| Packages and signatures | `tests/rpm/test_nisse_hw.sh --live` resolves and checks all of them with dnf | - |
| `iptsd` (touch and pen) | starts by itself through its udev rule, which matches the touch processor; nothing for nisse to switch on | that touch and pen work at all |
| `libwacom-surface` | replaces `libwacom` (dnf `--allowerasing`) | the pen's buttons and pressure |
| `kernel-surface-default-watchdog` | keeps the Surface kernel the default when Fedora ships a newer one | - |
| `surface-dtx-daemon`, `surface-control` | not installed: the first is for the Surface Book's detachable base; the second is a command line for performance modes | - |
| Rotation (`iio-sensor-proxy`) | in the image from Fedora, started on demand by its sensors | that the picture turns |
| On-screen keyboard | nisse's own, in the image | that it opens by touch |
| The cameras | nothing: UNVERIFIED | whether Fedora's libcamera is enough |
| The panel at the Surface Go's size | 1800x1200 at 150 percent is 1200x800 for programs, above the 1024x600 of N-901i's pictures | how it feels by touch |
