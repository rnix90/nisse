# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-daemon
Version:        0.1
Release:        73%{?dist}
Summary:        nisse daemon: AI sessions for the nisse panel
License:        GPL-2.0-or-later
BuildRequires:  cargo
BuildRequires:  gcc
BuildRequires:  systemd-rpm-macros
Requires:       dbus-common
# the password box before the methods only the person may use (N-812a)
Requires:       polkit
# the secrets ledger (N-706): the wallet through secret-tool, its item list through busctl
Requires:       /usr/bin/secret-tool
Requires:       /usr/bin/busctl
Requires:       nisse-release-common
# export and import (N-517b): the file is encrypted with gpg; the passwords sealed with systemd-creds; the wallet read
# through libsecret's Python bindings
Requires:       gnupg2
Requires:       tar
# the zone of the private networks, where the port for Sync is open (N-940d)
Requires:       firewalld-filesystem
Requires:       python3-gobject
Requires:       libsecret
Recommends:     nisse-snapshots
Recommends:     sudo
Recommends:     nisse-sudo
Recommends:     nisse-update
Recommends:     nisse-screen

Source1:        nisse-daemon.service
Source2:        org.nisse.Daemon1.service
Source3:        claude-settings.json
Source4:        managed-settings.json
Source5:        claude-marketplace.json
Source6:        claude-plugin.json
Source7:        claude-plugin-mcp.json
Source8:        managed-CLAUDE.md
Source9:        setup-preamble.md
Source10:       nisse-import@.service
Source11:       50-nisse-import.rules
Source12:       nisse-import-first-login.desktop
Source13:       nisse-baseline.service
Source14:       87-nisse-transfer.preset
Source15:       nisse-import-apps@.service
Source16:       org.nisse.confirm.policy
Source17:       12-nisse-confirm.rules
Source18:        codex-requirements.toml
Source19:        grok-requirements.toml
Source20:        nisse-sync-service.xml
Source21:        nisse-private-zone.xml
Source22:        org.nisse.Daemon1.desktop

%description
A user service on the session bus (org.nisse.Daemon1) that runs Claude Code
sessions for the nisse panel, routes them to the configured backend and keeps
an audit log. Includes the hook that records Claude Code's tool use and the
guardrail hook that holds deleting, overwriting and outbound actions of the
sessions it starts until a person approves them.

The package also installs a Claude Code managed settings file under /etc.
It makes every Claude Code run on this computer, including ones started from
a terminal, record its tool use in the same local audit log (one record per
tool call, marked as coming from a terminal). A second hook takes a system
snapshot before each message of such a session and another after it if the
session changed anything, so a bad change can be rolled back (it does nothing
where there is no snapshot support). The hooks only record and snapshot: they
never block or change a call, and the log stays on this computer. The same file
turns on a plugin that gives every Claude Code session the screen tools of
nisse-screen, beside whatever servers a person adds themselves. Remove the
file to stop all three for terminal sessions.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-daemon %{buildroot}%{_bindir}/nisse-daemon
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-audit-hook %{buildroot}%{_bindir}/nisse-audit-hook
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-guard-hook %{buildroot}%{_bindir}/nisse-guard-hook
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-turn-hook %{buildroot}%{_bindir}/nisse-turn-hook
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-tools-mcp %{buildroot}%{_bindir}/nisse-tools-mcp
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-jobs %{buildroot}%{_bindir}/nisse-jobs
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-secrets %{buildroot}%{_bindir}/nisse-secrets
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_userunitdir}/nisse-daemon.service
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-machine %{buildroot}%{_bindir}/nisse-machine
install -Dpm 0644 %{SOURCE10} %{buildroot}%{_unitdir}/nisse-import@.service
install -Dpm 0644 %{SOURCE15} %{buildroot}%{_unitdir}/nisse-import-apps@.service
install -Dpm 0644 %{SOURCE11} %{buildroot}%{_datadir}/polkit-1/rules.d/50-nisse-import.rules
# the password box before the person-only methods (N-812a)
install -Dpm 0644 %{SOURCE16} %{buildroot}%{_datadir}/polkit-1/actions/org.nisse.confirm.policy
install -Dpm 0644 %{SOURCE17} %{buildroot}%{_datadir}/polkit-1/rules.d/12-nisse-confirm.rules
install -Dpm 0644 %{SOURCE12} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-import-first-login.desktop
install -Dpm 0644 %{SOURCE13} %{buildroot}%{_unitdir}/nisse-baseline.service
install -Dpm 0644 %{SOURCE14} %{buildroot}%{_presetdir}/87-nisse-transfer.preset
install -d -m 0711 %{buildroot}%{_sharedstatedir}/nisse/import
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_datadir}/dbus-1/services/org.nisse.Daemon1.service
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_datadir}/nisse/claude-settings.json
# the approved preamble every setup session gets first (N-707), read by RunSetup (N-708)
install -Dpm 0644 %{SOURCE22} %{buildroot}%{_datadir}/applications/org.nisse.Daemon1.desktop
install -Dpm 0644 %{SOURCE20} %{buildroot}%{_prefix}/lib/firewalld/services/nisse-sync.xml
install -Dpm 0644 %{SOURCE21} %{buildroot}%{_prefix}/lib/firewalld/zones/nisse-private.xml
install -Dpm 0644 %{SOURCE9} %{buildroot}%{_datadir}/nisse/setup-preamble.md
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_sysconfdir}/claude-code/managed-settings.json
install -Dpm 0644 %{SOURCE18} %{buildroot}%{_sysconfdir}/codex/requirements.toml
install -Dpm 0644 %{SOURCE19} %{buildroot}%{_sysconfdir}/grok/requirements.toml
install -Dpm 0644 %{SOURCE19} %{buildroot}%{_sysconfdir}/grok/managed_config.toml
install -Dpm 0644 %{SOURCE8} %{buildroot}%{_sysconfdir}/claude-code/CLAUDE.md
plugins=%{buildroot}%{_datadir}/nisse/claude-plugins
install -Dpm 0644 %{SOURCE5} $plugins/.claude-plugin/marketplace.json
install -Dpm 0644 %{SOURCE6} $plugins/screen/.claude-plugin/plugin.json
install -Dpm 0644 %{SOURCE7} $plugins/screen/.mcp.json
install -Dpm 0644 %{nisse_root}/services/crates/nisse-proto/schema/daemon-protocol.schema.json %{buildroot}%{_datadir}/nisse/daemon-protocol.schema.json

%post
%systemd_post nisse-baseline.service

%preun
%systemd_preun nisse-baseline.service

%files
%license licenses/LICENSE
%{_bindir}/nisse-daemon
%{_bindir}/nisse-audit-hook
%{_bindir}/nisse-guard-hook
%{_bindir}/nisse-turn-hook
%{_bindir}/nisse-tools-mcp
%{_bindir}/nisse-jobs
%{_bindir}/nisse-secrets
%{_bindir}/nisse-machine
%{_unitdir}/nisse-import@.service
%{_unitdir}/nisse-import-apps@.service
%{_unitdir}/nisse-baseline.service
%{_presetdir}/87-nisse-transfer.preset
%{_datadir}/polkit-1/rules.d/50-nisse-import.rules
%{_datadir}/polkit-1/actions/org.nisse.confirm.policy
%{_datadir}/polkit-1/rules.d/12-nisse-confirm.rules
%config(noreplace) %{_sysconfdir}/xdg/autostart/nisse-import-first-login.desktop
%dir %attr(0711,root,root) %{_sharedstatedir}/nisse/import
%{_userunitdir}/nisse-daemon.service
%{_datadir}/dbus-1/services/org.nisse.Daemon1.service
%{_datadir}/applications/org.nisse.Daemon1.desktop
%{_prefix}/lib/firewalld/services/nisse-sync.xml
%{_prefix}/lib/firewalld/zones/nisse-private.xml
%{_datadir}/nisse/claude-settings.json
%{_datadir}/nisse/setup-preamble.md
%{_datadir}/nisse/claude-plugins/
%{_datadir}/nisse/daemon-protocol.schema.json
%dir %{_sysconfdir}/claude-code
%config(noreplace) %{_sysconfdir}/claude-code/managed-settings.json
%dir %{_sysconfdir}/codex
%config(noreplace) %{_sysconfdir}/codex/requirements.toml
%dir %{_sysconfdir}/grok
%config(noreplace) %{_sysconfdir}/grok/requirements.toml
%config(noreplace) %{_sysconfdir}/grok/managed_config.toml
%config(noreplace) %{_sysconfdir}/claude-code/CLAUDE.md

%changelog
* Sun Dec 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-73
- The setup status passes on how much of a long Windows install has arrived (N-927k)
- A status note of nisse-win-run that nobody keeps up to date any more is ignored: after a power cut the panel said "is being installed" for ever

* Fri Dec 25 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-72
- The Schedule box: events are found in the windows of watched apps, the person adds and hides them, and a paired device has the same (N-940i)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-71
- The local model's answers have a limit, and one that repeats itself line after line is stopped: a small model in a loop wrote until somebody stopped it (N-923f)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-70
- The wallet's service is started when nobody did (an automatic or fingerprint sign-in), so saved passwords, keys and the move to a new computer work there too; a wallet that is switched off is said in plain words (N-706)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-69
- The AI names the parts of Settings as the panel does now: Undo System Changes, Passwords and Keys (N-901r)
- Undoing a kept change still works after another one was refused (N-940g)
- Messages that were archived or answered are removed for good after seven days, as on the launcher (N-940d)
- A message seen by both the computer's app and the tablet's is one row in New Messages, and one action settles both (N-940e)
- A paired launcher can ask whether two messages are the same news (N-940e)
- What strangers wrote (watched windows, messages) is never given to an AI that always has tools: Codex, Grok or Antigravity (N-940)
- The code a phone scans offers only addresses the phone can reach: never the one Cloudflare WARP gives every device (N-940d)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-68
- A computer that has never been online gets answers from its local model without Claude Code, and a local model server that is still starting is waited for (N-923f)
- A watched app that shows no text has its window looked at by the local model; the picture never leaves the computer (N-940f)
- The gateway for a provider with only an OpenAI-style API: a port of nisse's own for the length of a turn, and the key stays in the daemon (N-921j)
- Change This has a third section, shell: the AI Native desktop itself, started again with the change and put back when it does not load (N-940g)
- New Messages does not wait while a model reads the watched windows (N-940)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-67
- Sync with paired phones and tablets over a private network (Tailscale or Cloudflare WARP) only: the port, the firewall zone, items, the watch list and widget choices (N-940d)
- An app watched from its title bar is read: the watch list has one spelling of an application id (N-940b)
- A notification an app updates no longer archives an item the person moved to To-Do; the same line later in the day comes back after an archive (N-940d)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-66
- Change This has a second section, layout (the look file), with its own instructions to the AI; any other section is refused (N-940g)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-65
- The migration file carries the private network (pick, VPN files, proxy settings) and the AI has private_network_status (N-928)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-64
- Export This Machine carries the network drives with their logins (inside the encrypted file) and the first login makes them for the person (N-929)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-63
- The Windows-like experience's line reaches a Codex turn as developer instructions; Unix-like turns are unchanged (N-925i)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-62
- The Activity signal: a plain phrase for the tool a turn has just started (N-901p)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-61
- Reading a watched app finds Qt applications whose accessible name is empty by their process name, and reads names and text without a property cache that Qt answers badly (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-60
- Reading the windows of watched apps through the accessibility bus, summarized by a local or (after one yes) a cloud model; GetWatchMode and SetCloudWatching (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-59
- Change This: ChangeSection, KeepChange, ChangeLoadFailed and UndoChange, the Keep? countdown, and a session confined to its staged folder (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-58
- The inbox of the AI Native shell: a notification monitor feeding items (kept only while AI Native is on), ListItems, SetItemState, UndoLastItemChange and ItemsChanged (N-940)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-57
- Grok Build and Antigravity drivers, written from the vendors' documentation and never seen running (N-921e, N-921d): Grok's managed hooks in /etc/grok, the guard and audit hooks read Grok's and Antigravity's payloads, the backend kind gemini is now antigravity, and the daemon keeps nisse's hooks in Antigravity's hooks file before each turn
- N-923k: an Ollama model of under 7 billion parameters (the packed-in one) answers chat only whatever the internet, one of 7 or more gets tools unless `tools = false` is set on its backend; the size is asked of Ollama and remembered; GetConfig tells the panel each model's size; the offline line now says it cannot change the computer (N-923j)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-56
- A person in the Windows-like experience has the AI told so (an appended system prompt line: real paths always, both paths when it says where something is); Unix-like adds nothing (N-925e)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-55
- GetSetupStatus also says what Windows programs are waiting for (windows: preparing, fixing or empty) from the file nisse-win-run writes (N-927g)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-54
- Codex driver (N-921c): the daemon runs `codex exec --json` for a Codex backend, with Codex's managed hooks (/etc/codex/requirements.toml) calling the same guard and audit; nisse-guard-hook --daemon-only and nisse-audit-hook --provider

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-53
- With pictures never sent to Claude and no eye chosen, the local model is the eye (N-923e)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-52
- Offline step-down (N-923d): with the internet away, a turn for a backend that needs it runs on the config's offline backend as chat only, and the chat is told once per spell offline; the system's default backends file is read when the person has none; the config gained `offline`

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-51
- N-921b and N-921f: backends of kind codex, gemini, grok (a vendor's own CLI signed in as the person) and api (another company's Anthropic-compatible address with a key kept in the wallet); a driver runner and a router that picks the runner by backend kind; a turn for an api backend reads its key from the wallet and nowhere else; a provider with no driver says so and never falls back to Claude Code

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-50
- The guard holds the screen's command line, nisse's state files under the built-in editors, moves out of the home, changes to the person's own services and shutdown targets; a job is judged where it runs; a damaged kill switch file is replaced by an engaged one at once (review N-812d)
- The file tools follow links before `..`, read at most what they return and only regular files; write_file as root no longer hangs on a large file; a terminal is not a serial port; a secret is held before it is flashed; a saved Wi-Fi network is changed, not added again; restoring a KDE setting the person never set deletes it; a window script KWin refused is a failure (review N-812d)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-49
- The methods only the person may use also ask polkit for the person's password, kept a few minutes for the asking process; a rule answers yes in the live session, and root's /etc/nisse/confirm-off turns the ask off for test machines (N-812a)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-48
- The person's message goes to the CLI on standard input in every mode; the audit and turn hooks stand aside only for the daemon's own session, not a nested one (N-812c)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-47
- Second review of Milestone 2: a caller that cannot be identified is refused on the person-only methods; the guard holds the home when it is the working folder, secrets read through Read/Grep/Edit, links, relative paths and the key folder, the git and container tools like the shell, and the ways out of nisse's watch; the kill switch also stops what the AI detached; approvals and the audit log hide passwords with symbols; the prompt comes last after a double dash; an unreadable kill switch file fails closed; a named pipe in ~/.ssh no longer hangs the secrets list; session units are protected services; RunSetup is person-only

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-46
- Review of Milestone 2: the import writes in the person's folders only as the person, decrypts and unpacks privately and belongs to the first account; the daemon refuses its own AI processes on the person-only methods; the kill switch stops the quiet jobs; run_with_secret hands the value over exactly; no guessable folder in /tmp

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-45
- Import: the list of apps to try again is written whole or not at all, and one that cannot be read is dropped once instead of failing every login (N-517c)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-44
- Import: apps that failed for a passing reason (no network at the first login) are kept and tried again at later logins by nisse-import-apps@NAME.service, until they install, are gone from their source, or five logins are spent (N-517c)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-43
- Import: the retry first drops dnf's generated cache (dnf clean dbcache), once; --refresh alone keeps a damaged file, as a fault scenario showed (N-517b)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-42
- Import: an app whose install failed on dnf's own cache is tried once more with fresh metadata (N-517b, found at GATE 5)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-41
- Import: the wallet is unlocked before the passwords go in, and a wallet still locked keeps the import for the next login (N-517b)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-40
- Import: setup creates the account only when it ends, so its import page now only checks the passphrase, applies the choices and keeps the file with its passphrase sealed; nisse-import@NAME.service brings in the apps, keys, settings and passwords at the person's first login and runs again until it succeeds (N-517b)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-39
- The sealed passwords' folder may be entered but not listed and the sealed file is root's alone, so the person's first-login autostart finds their own file (N-517b)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-38
- Export and import of a machine: nisse-machine; the passwords are sealed at setup and put in the wallet at the first login; the first-boot package baseline (N-517b)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-37
- Setup from the person's own description: RunSetup and GetSetupPrompt start a session titled Setup with the approved preamble first; the preamble ships here (N-707, N-708)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-36
- The secrets ledger: nisse-secrets, the list_secrets, ask_secret and run_with_secret tools (the value never reaches the model), and the daemon's secret asks and ledger for the panel (N-706)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-35
- Quiet jobs: nisse-jobs and the create_job, list_jobs, run_job and remove_job tools; the daemon's ListJobs and RemoveJob for the panel; the tools read dnf5's search output and route network changes through sudo (N-701, Stage 6 fixes)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-34
- The machine-wide CLAUDE.md tells every session to use nisse's tools first and not to go around a refused approval (N-615)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-33
- nisse's own AI tools (Stage 6): the plugin's system server nisse-tools-mcp with the package tools; the guard reads each tool's own guardrail class (N-601 to N-603)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-32
- ListUndo marks the changes an undo undid and lists each undo with how many changes it undid; Undo refuses a change that was undone already (N-311a)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-31
- GetSetupStatus reports no-room when the fetch of Claude Code found too little free space (N-515d)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-30
- Say the kill switch to screen control again until it is taken; keep fewer screen key names in the log (N-621)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-29
- The settings are told which model setup made the eye (N-621)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-28
- A stopping daemon takes back its waiting approval, so screen control is not left held (N-621)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-27
- Tells the screen service when an approval is waiting, and says when an AI is using the screen (GetScreenUse, ScreenUseChanged) (N-621)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-26
- Every Claude Code session gets the screen tools, through a plugin the machine-wide settings turn on; looking at the screen is not a change for snapshots; what is typed there is not written to approvals or the audit log (N-621)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-25
- The kill switch reaches screen control: the daemon tells the screen service when it is turned on or off, and how it stands at start (N-621)

* Wed Nov 25 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-24
- The audit log never writes secrets or over-long text: every record passes the nisse-audit library, which replaces keys, tokens, passwords and private keys with a [redacted: kind] marker, cuts any text at 8 KB, and sets a changed field saying what it did; the protocol schema gains that field (N-219c)

* Sat Nov 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-23
- ListUndo and Undo: the changes nisse made as a list a person can go back to, and the undo through nisse-rollback and sudo -A (N-311)

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-22
- nisse-turn-hook: a snapshot pair around each turn of a terminal or remote-access Claude session, from the machine-wide managed settings (UserPromptSubmit, PreToolUse, Stop); daemon sessions are skipped (N-306b)

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-21
- Sessions the daemon starts find the nisse sudo shim first on their PATH, so in limited sudo mode their sudo asks through a password popup (N-306a)

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-20
- A snapshot pair around every AI turn through nisse-snapshot-batch and sudo: pre before the turn, post after one that changed things, the pair removed after a turn that only read; both ids in the audit log (N-306)

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-19
- Device pairing: StartPairing, CompletePairing, ListDevices, RevokeDevice and signed DeviceCall (Ed25519), kept in devices.json

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-18
- Event log per session (EventsSince, SessionEvent) and the shared protocol types; the contract schema is installed

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-17
- GetSetupStatus (first-boot Claude Code fetch state)

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-16
- SearchAudit and ExportAudit

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-15
- GetConfig and SetConfig: the settings panel edits and saves the config (checked, with a backup)

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-14
- Kill switch: GetKillSwitch, EngageKillSwitch, ReleaseKillSwitch and killswitch.json

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-13
- Usage status: GetUsage, RefreshUsage, the UsageChanged signal and usage.json

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- Backend reachability probe, named fallbacks (switchable), ResolveBackend

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- A session can be pointed at a configured backend: SetSessionBackend and ListBackends

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- Stricter backends.toml: categories, per-backend checks (a typo no longer routes nothing)

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- Supervised mode: a denied or expired approval leaves a was-not-allowed line in the chat

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- Remote access switch: GetRemoteAccess, SetRemoteAccess and the remote-control server it supervises

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- Per-session reload-after-reboot level (always, library, drop) and the library

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- Sessions made in the same millisecond keep their creation order

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- Session list for tabs: ListSessions, RenameSession, CloseSession and the SessionsChanged signal

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- Guardrail hook for daemon sessions (classifier plus approval hold); the watchdog does not count a held call as hung

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Audit hook for terminal sessions: managed settings (audit only, never blocks), source field, NISSE_SESSION so daemon sessions are recorded once

* Mon Nov 02 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- Per-session queue, Cancel, persistent sessions, CLI timeout and the authority switch; require nisse-release-common (owner of /usr/share/nisse)

* Thu Oct 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package
