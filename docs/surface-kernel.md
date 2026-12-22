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

## Two ways to the same goal (asked of Bert)

- Trust the linux-surface certificate: enroll `surface.cer` at install. Nothing to re-sign; nisse mirrors their binaries as they are.
- Re-sign with nisse's own key (the original N-909 design): unpack `kernel-surface-core`, sign `vmlinuz` with the nisse Machine Owner Key, rebuild the
  package, and enroll the nisse certificate. nisse then controls the key and its replacement, at the cost of re-signing every kernel update and holding
  a second signing key (the key of N-903 is the repo key, not necessarily the same).

Either way the enrollment step is interactive, and the Surface Go proof (N-911) is the only real test. Until that is chosen, `nisse-hw` keeps its
current behavior: it installs the linux-surface kernel only with Secure Boot off (`waiting-for-secure-boot-off`).
