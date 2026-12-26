# The private network step (N-928; built 2026-12-23)

First-boot setup offers to join a private network. Decided with Bert (2026-12-22 and 2026-12-23): Tailscale, Cloudflare WARP, a WireGuard or OpenVPN file the person brings, and
proxy settings; skippable (None is the default) and changeable later in Settings; **most important: everything about it travels in the setup migration file.**

## The five decisions

1. Which services: Tailscale, Cloudflare WARP, a VPN file (WireGuard or OpenVPN), proxy settings (answered 2026-12-22).
2. Where the step sits: a first-boot setup page ("Private Network", order 81, after "Your AI"); sign-in happens after the first login, because setup has no browser (2026-12-23).
3. What the image ships: only WireGuard (`wireguard-tools`) and NetworkManager's OpenVPN, OpenConnect and VPNC plugins. Tailscale and Cloudflare WARP are fetched when picked (2026-12-23).
4. Team or organization sign-in (a team name, an auth key): kept in the person's KDE wallet (`private-network-team`, `private-network-key`) and carried in the encrypted
   part of the migration file by the wallet part. Never in a config file, never in the repo or the image (2026-12-23).
5. When the network is down: a quiet line in the tray tooltip ("Private Network Is Down"), no icon change, no pop-up; the AI says why when asked (`private_network_status`)
   and never changes network settings without the guard's approval (2026-12-23).

## What the spike found (build VM, Fedora 44, 2026-12-23)

| Piece | Where it comes from |
|---|---|
| Tailscale 1.94 | Fedora's repository (`tailscale`), BSD-3-Clause |
| WireGuard tools | Fedora (`wireguard-tools`); NetworkManager 1.56 imports and runs WireGuard itself |
| OpenVPN, OpenConnect, VPNC | Fedora (`NetworkManager-openvpn`, `-openconnect`, `-vpnc`) |
| Cloudflare WARP | not in Fedora; Cloudflare's own repository `https://pkg.cloudflareclient.com/rpm/$releasever` (it answers for Fedora 43 and 44), key fingerprint `C068A2B5771775193CBE1F2F6E2DD2174FA1C3BA` ("Cloudflare Package Repository"), proprietary terms |
| NetworkManager and WireGuard | `nmcli connection import type wireguard file F` works; **`nmcli connection export` does not work for WireGuard** ("the connection is not VPN"), so nisse keeps a private copy of every VPN file it imports and that copy is what travels |
| Privileges | adding a profile needs an active local session (a plain ssh login gets "Insufficient privileges"), which the person has after login |

Read from the real WARP on 2026-12-26 (2026.9.3927): `warp-cli registration new [ORGANIZATION]` is the sign-in, with or without a team; the old `teams-enroll` is gone, and
nisse called it until 0.1-3, so a team could never sign in. Its package starts and enables `warp-svc` itself, and opens its own window at every login (an XDG autostart entry).
Not verified: a real sign-in to Tailscale or WARP (no account in the build VM).

## What was built

- **Setup choice** `private-network` (enum: None, Tailscale, Cloudflare WARP, A VPN File), applied by `nisse-private-network-setup` (records the pick in `/var/lib/nisse/private-network`; installs nothing). An option's `needs` has the Options page tick the catalog item: `tailscale` (Fedora) or `warp` (Cloudflare's repository, with terms and an Accept).
- **`nisse-private-network`** (Rust, `services/crates/nisse-private-network`), as the person: `status` (JSON: connected, starting, signed-out, stopped, not-installed, not-picked), `pick`,
  `connect [--team NAME]` and `disconnect` (they may print an address to open or ask for the administrator's password; a service that already runs is not asked about),
  `warp-signed-in` (an exit code), `import-file FILE` (WireGuard or OpenVPN, kind read from the content, a private copy kept
  under `~/.config/nisse/vpn` at mode 0600, then handed to NetworkManager), `set-team` and `set-key` (value on standard input, to the wallet), `export` and `import` (the bundle below).
- **The first login** (changed 2026-12-26 after Bert's first login on the mini PC, where a terminal, a password box and WARP's own window opened on top of each other): no window
  opens by itself. Once nisse's own setup window is closed, one notice offers the sign-in (Sign In or Not Now), once. The button opens `nisse-private-network-window`, which asks
  what is missing (WARP's team name, the VPN file), opens the sign-in page in the browser and says how it ended. "Connect to Private Network" in the menu and a changed pick in
  Settings open the same. WARP's own window waits for the sign-in (`50-nisse.conf` for its autostart unit) and is only a tray icon after it.
- **Tailscale** is started and signed in by one program run as root (`nisse-tailscale-up`), so its password box comes once and says what it is for; an auth key goes to its
  standard input.
- **The migration file** (`nisse-transfer`): a `network` part with the pick, every VPN file imported through nisse and the `[Proxy Settings]` group of KDE's `kioslaverc`; the team name and key go with the wallet part. At the first login the part is put in place AS the person (their NetworkManager profiles, their proxy file); a profile NetworkManager already has is skipped; a refusal is named in the notification ("Not brought over: 1 VPN file.").
- **Status**: the panel asks `nisse-private-network status` every two minutes (after a 30 second wait at login) and adds "Private Network Is Down" to the tray tooltip when it is signed out, stopped or not installed. The AI has the tool `private_network_status`.
- **Tests**: 10 library tests and 3 command tests (`nisse-private-network`), the drives-style round trips in `nisse-transfer`, `tst_privatenetwork` and the tray tooltip test in the panel, the Settings hook in `tst_choicestore`, the tool test, and `tests/rpm/test_nisse_private_network.sh` (files, the setup script, the engine lists the choice, the first-login offer and the file chooser with stand-in programs).

## Limits, said plainly

- A VPN profile added by hand with `nmcli` or Settings (not through `nisse-private-network import-file`) is not in the migration file: NetworkManager cannot export WireGuard, so nisse only carries what it kept. OpenVPN profiles added by hand are not carried either.
- Tailscale's own state (its machine key) is not carried: a new computer signs in again, with the auth key from the wallet when there is one.
- Proxy settings are KDE's (System Settings, Network, Proxy). Programs that ignore KDE's proxy (most command-line ones) are not set; an `environment.d` file is not written.
- WARP's team sign-in (`warp-cli registration new TEAM`) opens the browser for the organization's sign-in: nisse cannot complete that for the person.
- Not seen on a real install or with a real Tailscale or WARP account.
