# Moving to a new computer (N-517b)

nisse can pack one computer into a single encrypted file and bring it into a fresh install during setup.

## Export

Settings, Export This Machine: choose where the file goes (a USB stick is suggested when one is in), type a passphrase of at
least 8 characters twice and press Export. On the command line, as yourself:

```
nisse-machine export --out /run/media/you/STICK/laptop.nisse < passphrase-file
```

The passphrase is read from standard input, never taken as an argument. The parts are gathered in your runtime folder
(memory, never the disk), packed with tar and encrypted with `gpg --symmetric` (AES-256). nisse adds no cryptography of its
own. What goes in:

| Part | What |
|---|---|
| Choices | what setup asked (`nisse-choices export`) |
| Settings | the panel's and the AI's settings, the setup description |
| Apps | packages you installed after setup (not in the first-boot list of what the image came with) and Flatpak apps |
| Passwords | every item in your wallet (KDE Wallet), with its label and attributes |
| Keys | your SSH keys, your GPG secret keys and their trust |
| Chromium | saved logins and cookies (their key travels in the wallet) |
| Private network | the pick (Tailscale, Cloudflare WARP or a VPN file), the WireGuard and OpenVPN files imported through nisse, and KDE's proxy settings (N-928); the team name and auth key travel in the Passwords part |
| Drives | the network drives of Map Network Drive with their user names and passwords (N-929); asking for them shows a password prompt, because the logins are in files only root can read |

A part that cannot be read is skipped and named in the answer; the rest still go in. Documents, pictures and other files are
not in it: copy those yourself.

## Import

Setup's Import From Another nisse page comes right after the keyboard page, so the passphrase is typed with your own layout.
Choose the file, type the passphrase and press Import. Setup's helper runs, as root,
`nisse-machine stage --file FILE` with the passphrase on its standard input: it unpacks into a root-only folder in memory
(`/run/nisse-import`) to check the passphrase (a wrong passphrase or a damaged file stops here, in words, and nothing is
imported), applies the choices at once so the later pages show them, and wipes that folder. It keeps the file, still
encrypted, as `/var/lib/nisse/import/machine.nisse` and seals its passphrase with `systemd-creds encrypt` (bound to this
computer, and to its TPM when it has one) as `passphrase.cred`, both root's alone. Nothing is unpacked to the disk.

The rest waits for your first login: setup creates your account only when it ends, and the wallet only opens when you log in.

## The first login

An autostart entry starts `nisse-import@NAME.service`, a system service for your account alone (a polkit rule lets a person
in an active local session start only their own instance, never the setup account's). systemd unseals the passphrase into
the service's own memory-backed credentials folder and `nisse-machine finish --user NAME` unpacks into memory again, then:

1. installs the apps one at a time (one already here is skipped; one that is gone is named and the rest go on);
2. puts the keys, settings and Chromium files in your home with your ownership and private modes;
3. imports the GPG keys as you;
4. puts the passwords in your wallet as you, over your session bus (`nisse-machine fill-wallet`, the passwords on its
   standard input);
5. puts the private network in place as you (`nisse-private-network import`: the pick, your VPN profiles in NetworkManager, the proxy settings); see `docs/private-network.md`;
6. makes the network drives for you (`nisse-mounts import`, as root, the drives on its standard input): the same letters when they are free,
   the next free one when not; a drive already there is left alone. See `docs/network-mounts.md`.

The folder in memory is wiped either way. The kept file and its sealed passphrase are deleted only when the passwords are in;
otherwise the import runs again at your next login. A notification says when it starts and, when it ends, what did not
come over.

An app that could not be installed for a passing reason (no network at the first login, a mirror down) is kept on a short
list, `/var/lib/nisse/import/retry-apps.json`, and tried again at each later login by `nisse-import-apps@NAME.service`
(`nisse-machine retry-apps`; the same polkit rule allows the person's own instance), until it is installed, is gone from its
source, or five logins have tried it; the notification says which. An app that is gone from its source is named once and not
tried again. A failure of dnf's own cache is tried once more at once, after `dnf clean dbcache`.

## Limits

- The file is as safe as its passphrase. Anyone with both can read everything in it.
- Until your first login the file and its sealed passphrase rest on the disk. They can be opened only on that computer and
  only by root; without a TPM the key that seals the passphrase is on the same disk, so the disk alone could open it.
- Whoever logs in first after setup gets the import.
- An app that is not in the new computer's repositories is named and skipped.
- Chromium's cookies may be refused by a site that ties a login to the old computer.
