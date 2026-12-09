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

A part that cannot be read is skipped and named in the answer; the rest still go in. Documents, pictures and other files are
not in it: copy those yourself.

## Import

Setup's Import From Another nisse page comes right after the keyboard page, so the passphrase is typed with your own layout.
Choose the file, type the passphrase and press Import. Setup's helper then runs, as root:

1. `nisse-machine stage --file FILE` checks the passphrase and unpacks into a root-only folder in memory
   (`/run/nisse-import`). A wrong passphrase or a damaged file stops here, in words, and nothing is imported. The choices are
   applied at once.
2. `nisse-machine finish --user NAME`, once the account exists: installs the apps one at a time (one that is gone is named
   and the rest go on), puts the keys, settings and Chromium files in your home with your ownership and private modes,
   imports the GPG keys as you, and seals the passwords with `systemd-creds encrypt` (bound to this computer, and to its
   TPM when it has one) into `/var/lib/nisse/import/NAME.cred`, root's alone. The folder in memory is wiped.

## The first login

The passwords cannot go into the wallet during setup: the wallet only opens when you log in. At your first login an autostart
entry starts `nisse-import-wallet@NAME.service`, a system service that runs as you: systemd unseals the passwords into the
service's own memory-backed credentials folder, `nisse-machine fill-wallet` puts them in your wallet over your session bus,
and the sealed file is deleted. A notification says when it is done. A polkit rule lets a person in an active local session
start only their own instance of that service; the autostart does nothing when no sealed file waits.

## Limits

- The file is as safe as its passphrase. Anyone with both can read everything in it.
- The sealed passwords can be opened only on the computer that sealed them, and only by root or the service above.
- An app that is not in the new computer's repositories is named and skipped.
- Chromium's cookies may be refused by a site that ties a login to the old computer.
