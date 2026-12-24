# nisse's AI tools (N-618)

The tools the AI uses to run the computer (Stage 6). Claude Code starts them as the nisse plugin's `system` server, so the model
sees each as `mcp__plugin_nisse_system__<name>`. Every call is written to the audit log by `nisse-audit-hook`; a call that is
**held** waits for the person's approval in the panel (`nisse-guard-hook`, design 6.4), and a refused one does not run. Root
work goes through sudo, the AI's own route (N-306a). The AI's shell stays too (Bert, N-614); there the guardrails are
advisory, in the tools they are enforced. A test (`services/crates/nisse-tools/tests/catalogue.rs`) fails when a tool is
missing here or this lists one that does not exist.

Guardrail classes: **delete** (gone for good, no snapshot keeps it), **overwrite** (replaced, no snapshot keeps it),
**outbound** (changes something on another computer), **protected** (stops what nisse or the session depends on),
**secret** (reads or moves a secret; Bert, N-616).

## Packages

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `search_packages` | Searches the repositories by name and summary. | Never. | Nothing to undo. |
| `install_packages` | Installs packages with dnf. | Never: the dnf transaction gets its own snapshot pair. | Undo System Changes in Settings, or remove_packages. |
| `remove_packages` | Removes packages with dnf. | Never: the dnf transaction gets its own snapshot pair. | Undo System Changes in Settings, or install_packages. |
| `update_packages` | Updates through safe-apply (snapshot, update, health check after the restart). | Never. | Undone by itself if the health check fails; otherwise Undo System Changes in Settings. |

## Services

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `list_services` | Lists the system's (or the person's own) services and their state. | Never. | Nothing to undo. |
| `change_service` | Starts, stops, restarts, enables, disables, masks or unmasks one service. | Stopping, restarting, disabling or masking a unit nisse or the session depends on (nisse-*, snapper, NetworkManager, logind, the login screen, D-Bus, polkit, journald, plasma-*), or stopping a target everything stands on (sysinit, basic, local-fs, multi-user, graphical): **protected**. Starting a target that shuts down or leaves the session (poweroff, reboot, rescue, emergency), and any change to the person's own services (scope user, which run outside nisse's watch): **protected**. | The opposite action. |

## Files

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `read_file` | Reads a text file (a regular file only, at most max_bytes of it). | It is a secret (private SSH keys, ~/.gnupg, the KDE wallet, saved passwords, browser logins): **secret**. | Nothing to undo. |
| `write_file` | Writes a text file; a system file through sudo with as_root. | It replaces an existing file in the home: **overwrite**; it is a secret: **secret**; it is nisse's state or the person's own units (~/.config/nisse, ~/.local/state/nisse, ~/.config/systemd/user): **protected**. | A system file: Undo System Changes in Settings. A new file: delete it. |
| `move_path` | Moves or renames a file or folder. | It moves a secret: **secret**; it moves something out of the home: **delete**; it moves nisse's state: **protected**; it lands on an existing home file: **overwrite**. | Move it back. |
| `delete_path` | Moves to the trash; with permanent, deletes for good. | For good, in the home: **delete**; a secret: **secret**; nisse's state: **protected**. | Restore from the trash; a system file deleted for good: Undo System Changes in Settings. |

## Network

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `network_status` | Each network device, its kind, state and connection. | Never. | Nothing to undo. |
| `private_network_status` | The private network picked at setup (Tailscale, Cloudflare WARP or a VPN file) and whether it is up, signed out, stopped or not installed. | Never. | Nothing to undo. |
| `scan_wifi` | Scans for Wi-Fi networks. | Never. | Nothing to undo. |
| `connect_wifi` | Joins a Wi-Fi network; the password goes to NetworkManager on standard input, and a known network's profile is changed rather than added again. | Never. | Join the earlier network, or delete the connection. |
| `set_dns` | Sets a connection's DNS servers and brings it up again. | Never. | set_dns with the old servers, or back to automatic. |
| `vpn` | Imports a WireGuard or OpenVPN file, or brings a VPN up or down. | Never. | Bring it down, or delete the connection. |

## Hardware

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `list_hardware` | The USB and PCI devices. | Never. | Nothing to undo. |
| `bluetooth` | Lists devices, turns the adapter on or off, pairs, connects, disconnects, removes. | Never. | The opposite action. |
| `audio_status` | The audio devices, streams and default output. | Never. | Nothing to undo. |
| `set_volume` | The default output's volume, 0 to 150 percent. | Never. | set_volume again. |
| `set_mute` | Mutes or unmutes the default output. | Never. | set_mute with the other value. |
| `display_info` | The displays: outputs, modes, scale, position. | Never. | Nothing to undo. |
| `set_display` | One display's mode, scale, or on and off. | Never. | Set the old value again (display_info shows it). |
| `power_status` | Batteries, power supply and the power profile. | Never. | Nothing to undo. |
| `set_power_profile` | power-saver, balanced or performance. | Never. | Set the old profile again. |

## KDE settings

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `get_kde_setting` | Reads one setting (file, group, key). | Never. | Nothing to undo. |
| `set_kde_setting` | Changes one setting and keeps the old value. | Never. | restore_kde_setting. |
| `restore_kde_setting` | Puts back the setting changed last (again for the one before); a key the person's own file did not set is deleted, so the shipped default applies again. | Never. | set_kde_setting with the value it had. |

## Windows and the desktop

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `list_windows` | The open windows by title. | Never. | Nothing to undo. |
| `window_action` | Activates, closes, minimizes, maximizes, restores or toggles full screen for a window by its title. | Never. | The opposite action; a closed window: launch_app. |
| `launch_app` | Starts an app by its desktop id. | Never. | Close it with window_action. |
| `switch_desktop` | Switches to a virtual desktop by number. | Never. | Switch back. |
| `run_shortcut` | Runs a global shortcut by its name. | Never. | Run it again, or the opposite shortcut. |

## Dev environments

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `git` | Runs git in a repository. | push, send-email, request-pull: **outbound**. | Local history: git reset or revert; a push only by another push. |
| `list_containers` | The podman containers and toolbox environments. | Never. | Nothing to undo. |
| `run_in_container` | Runs a command in a toolbox environment, made first if asked. | Never. | Remove the container. |
| `list_toolchains` | The compilers and language tools installed, with versions. | Never. | Nothing to undo. |

## Devices

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `list_serial_ports` | The serial ports a board can be on. | Never. | Nothing to undo. |
| `read_serial` | What a board prints, for a few seconds. | Never. | Nothing to undo. |
| `flash_board` | Writes a firmware file to an ESP32 with esptool. | The file is a secret: **secret**. Otherwise never: flashing a board is a normal action (N-611 ruling). | Flash the earlier firmware again, if it was kept. |

## Quiet jobs

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `create_job` | Makes a job: a shell command on a schedule, run as the person, silent when it works (N-701). | When its command would be held in the shell (a delete, something sent out, a secret read): judged once, when the job is made. | remove_job, or Stop in the panel. |
| `list_jobs` | The jobs, with their purpose, schedule, owning session and last result. | Never. | Nothing to undo. |
| `run_job` | Runs a job once now, in the background. | Never: the job was judged when it was made. | As the job's own work is undone. |
| `remove_job` | Stops a job's timer and deletes it. | Never. | create_job makes it again. |

## Secrets

| Tool | What it does | Held when | Undo |
|---|---|---|---|
| `list_secrets` | Every secret this computer keeps, by area, without a value (N-706). | Never. | Nothing to undo. |
| `ask_secret` | Asks the person for a secret in the panel; it is saved in their wallet and never seen by the AI. | Never: the person answers it. | Remove it in Settings, under Passwords and Keys. |
| `run_with_secret` | Runs a command with a secret in an environment variable or on stdin; the value is masked in the output. | When its command would be held in the shell (a secret sent out, say). | As the command's own work is undone. |
