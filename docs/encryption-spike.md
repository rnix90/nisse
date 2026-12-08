# Disk encryption and TPM unlock: spike (N-518)

Decided by Bert, 2026-12-08: **a TPM choice after install.** The installer stays as it is. When the root disk is encrypted and the
computer has a TPM 2.0, the first-boot setup (and Settings) offers to unlock the disk with the computer's chip; the person types the
disk passphrase once, the TPM opens the disk at boot from then on, and the passphrase keeps working.

## What the 2026-12-08 image has

- The installer (Anaconda WebUI 68) has an "Encrypt my data" checkbox on its storage page: LUKS2 with a passphrase, off by default.
  `/etc/anaconda/anaconda.conf` sets `luks_version = luks2`; there is no option that makes encryption the default, and the
  installer has no TPM option. (Red Hat's request for one, bug 1868681, is still open.)
- Everything the TPM route needs is already in the image: `systemd-cryptenroll`, dracut's `73tpm2-tss` module, the TPM2
  libraries (`libtss2-esys`), and `clevis`.

## Spike in the build VM (swtpm, a software TPM, over its TCP socket)

1. An open LUKS2 volume cannot give up its volume key to root: LUKS2 keeps it in the kernel keyring, so
   `dmsetup table --showkeys` shows a keyring reference, not the key. **The passphrase is needed once to enroll the TPM.** (The
   idea of adding a temporary key through the volume key does not work, by design.)
2. `systemd-cryptenroll --unlock-key-file=PASS --tpm2-device=swtpm: --tpm2-pcrs=7 DISK` added key slot 1 with a `systemd-tpm2`
   token.
3. `systemd-cryptsetup attach NAME DISK - tpm2-device=swtpm:,headless=true` opened the volume with the TPM alone, no prompt.
4. The passphrase still opens it.
5. In crypttab-style options the TCTI must not contain a comma (`swtpm:host=...,port=...` breaks the option list; plain `swtpm:`
   uses the default localhost:2321). On a real machine the option is `tpm2-device=auto`.
6. swtpm's PCR 7 is empty, so systemd warns that the PCR policy is "effectively unenforced". On real firmware PCR 7 holds the
   Secure Boot state, which is what binds the key to this machine's boot chain.

## What cannot be tested in these VMs

The QEMU machines on the Windows host have no TPM device, so the real thing, the root disk opened by the TPM during boot, is a check
on real hardware (Stage 9). The build VM covers everything up to it: the enrollment helper against swtpm, the crypttab line, and the
initramfs carrying the tpm2-tss module.
