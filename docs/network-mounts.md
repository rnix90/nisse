# Network drives (N-901q part 2, N-929; built 2026-12-23)

Windows shares and NFS exports a person maps to a drive letter (Windows-like) or a folder under `/mnt/nisse` (both). Decided with Bert: SMB and NFS first; a mount that
fails never blocks the boot (it is mounted on first use); a login is kept in a file only root can read (his answer to "where should a saved password live" on 2026-12-23;
the export keeps it only in its encrypted part, see "Not built yet").

## What was measured first (build VM, a Samba server and an NFS server on this computer)

- SMB with `uid=,gid=,file_mode=0755,dir_mode=0755,noperm,nofail,_netdev` and a `credentials=` file mounts in 0.7 s; every file is owned by the person and a write works; the server
  decides what is allowed (`noperm`), the way Windows treats a mapped drive.
- As an `.automount` plus `.mount` pair: first use mounts it (0.07 s); with the server stopped the first use fails in under a second ("No such device"), the automount stays active
  and the share is there again as soon as the server is. Only the automount is enabled, so nothing waits for the network at boot.
- NFS (v4.2, `soft,timeo=50,retrans=2`) mounts the same way. NFS has no per-user login here; the files belong to whoever the server says.
- A share name with a space (`my share`) works in a `.mount` unit.

## What exists

- `nisse-mounts` (Rust, `services/crates/nisse-mounts`): `list`, `add`, `remove`, `apply`. A drive is `/etc/nisse/mounts.d/NAME.toml` (no secret), `NAME.cred` (mode 0600, only for a
  login) and the units `mnt-nisse-NAME.mount` and `.automount` made from it. A person's own run asks for the password through pkexec and hands the password on over standard input;
  it is never on a command line, in a unit or in the listing. Everything that reaches a unit file is checked (host, share, name, login), so nothing can add a line to a unit.
  Changes are written to the journal (`logger -t nisse-mounts`).
- Letters: a drive asks for a letter (the first free one from Z down, as Windows offers them); `nisse-drives` lists the mapped drives with the letters they asked for, named
  `Photos (\\server\Photos) (Z:)`, and never takes a letter a local disk already holds.
- `nisse-netdrive` (Qt, `netdrive/`): the Map Network Drive window (drive, folder in any of `\\server\share`, `//server/share`, `smb://...`, `server:/export`; different credentials;
  read only) and the list of drives with Disconnect. In the Windows-like experience only (hook `40-network-drive`): a menu entry, a right-click action on folders, and an extra action on the
  file manager's taskbar button (a copy of Dolphin's desktop file with one more action, made again at every login and never over a copy the person made themselves).
- The 2 GB partition of Bert's install notes (almost certainly `/boot`) is kept out of the file manager's list by a udev rule (`nisse-drives` 0.1-2).
- Tests: 7 library tests, a real-Samba run (`tests/shell/test_network_mounts.sh`: add, mount on first use, ownership, write, listed as connected, server stopped, server back, remove),
  9 store tests and 8 window tests (`netdrive/tests`), an RPM test with the real window (`tests/rpm/test_nisse_netdrive.sh`), 3 drive-letter tests.
  `docs/screenshots/n925m/map-network-drive.png` is the window.

## Not built yet (N-929 stays open for these)

- (Done 2026-12-23: the drives travel in the Export This Machine file, `docs/machine-transfer.md`; `nisse-mounts export` and `import`; tests in `nisse-mounts` and `nisse-transfer`.) A drive's login is read through pkexec at export, so exporting shows one password prompt when drives are mapped; not seen on a real machine.
- (Done 2026-12-24: Settings has a Network Drives part for the Unix-like experience only, `panel/qml/NetworkDrivesView.qml`: a sentence and a Map a Network Drive button that opens the same window, which maps a drive and lists the mapped ones with Disconnect. It is shown when the person's own experience, read by the experience program, is unix-like. Tests: `tst_netdrives.qml`, a ConfigView test and a ChoiceStore test; not seen on a real screen.)
- The right-click action shows on every folder, not only on This PC: Dolphin's service menus have no way to say "only this folder". The taskbar action and the menu entry are exact.
- Not seen on a real install; the pictures are the window under Xvfb. A share with a login was mounted for real only through the command line.
- Windows-style permissions beyond "the server decides" (for example showing a read-only mark) are not built.
