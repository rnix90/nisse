# Unlock the disk with this computer's chip (N-518d)

When the disk is encrypted (the installer's "Encrypt my data", LUKS2) and the computer has a TPM 2.0 chip, nisse can let the
chip open the disk at start, so the disk passphrase is needed only when something changes. The passphrase keeps working.
The design and what was proven in a VM are in `docs/encryption-spike.md`.

## Where it is offered

- **Setup**: the page Unlock with This Computer's Chip, after Import From Another nisse, shown only with LUKS2 and a TPM 2.0.
- **Settings**: the section of the same name, shown only there too; on and off ask for an administrator's password every time
  (the polkit action `org.nisse.tpm-unlock`).

The disk passphrase goes straight to the root helper on its standard input, never through the choices engine (whose answers
Export This Machine carries), and is never stored (Bert, 2026-12-09).

## What it does

`/usr/libexec/nisse/nisse-tpm-unlock` (in nisse-boot):

- `status` (anyone): whether the root file system is on a LUKS2 volume and `/sys/class/tpm/tpm0` is a TPM 2.0, and whether it
  is on.
- `enable` (root, the passphrase on standard input): `systemd-cryptenroll --tpm2-device=auto --tpm2-pcrs=7` adds a key slot
  bound to the chip and the Secure Boot state (PCR 7); `tpm2-device=auto` goes on the root's line in `/etc/crypttab`;
  `/etc/dracut.conf.d/90-nisse-tpm2.conf` adds the `tpm2-tss` module and the boot images are rebuilt. The passphrase is in a
  root-only file in `/run` only while `systemd-cryptenroll` reads it. A wrong passphrase changes nothing.
- `disable` (root): wipes the chip's key slot and takes the option and the module out again.

## Limits

- A firmware update or a change to Secure Boot changes PCR 7: the chip then does not open the disk, and the passphrase is
  asked for at start, as before.
- The VMs here have no TPM, so the boot itself with a real chip is a Stage 9 check on real hardware; the build VM tests the
  helper against a software TPM (`tests/e2e/test_tpm_unlock_swtpm.sh`).
