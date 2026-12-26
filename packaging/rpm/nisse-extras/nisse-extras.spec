# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-extras
Version:        0.1
Release:        16%{?dist}
Summary:        The menu of proprietary and third-party options in the first-boot wizard
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cargo
BuildRequires:  gcc
BuildRequires:  systemd-rpm-macros
%{?systemd_requires}
Requires:       dnf
Requires:       rpm
Requires:       curl
Requires:       gnupg2
# the board families fetch with git and unpack with tar; ESP-IDF's own installer needs Python
Requires:       git
Requires:       tar
Requires:       python3
# the signing keys of RPM Fusion ship here, so none is downloaded for them
Requires:       distribution-gpg-keys
# the local eye: Ollama's archive is zstd
Requires:       zstd
# Settings deletes the kept local model through pkexec
Requires:       polkit
# ss, to see that the local model's own service is what answers on its port
Requires:       iproute
# the manifest key `terms` of an option arrives in nisse-choices 0.1-6; an older engine rejects the whole manifest
Requires:       nisse-choices >= 0.1-6
# a setup program older than 0.1-9 would apply an option with terms without asking
Conflicts:      nisse-setup < 0.1-9
# the retry notice: runuser (util-linux), notify-send (libnotify), loginctl (systemd)
Requires:       util-linux
Requires:       /usr/bin/notify-send
Requires:       systemd

Source1:        choice-extras.toml
Source2:        nisse-extras-retry
Source3:        nisse-extras-retry.service
Source4:        85-nisse-extras.preset
Source5:        nisse-fetch-board
Source6:        choice-boards.toml
Source7:        nisse-boards.sh
Source8:        nisse-browser-setup
Source9:        choice-browser.toml
Source10:       mimeapps.list
Source11:       nisse-fetch-ollama
Source12:       nisse-eye-setup
Source13:       choice-eye.toml
Source14:       nisse-ollama.service
Source15:       nisse-ollama.sysusers
Source16:       nisse-eye-install.service
Source17:       org.nisse.eye.policy
Source18:       nisse-extras.tmpfiles

%description
Software that is not part of nisse or Fedora, offered as a list of options the
person ticks in the first-boot wizard: Cisco's OpenH264, extra video codecs and
hardware decoding from RPM Fusion, the full-codec build of Sunshine, Google
Chrome, Steam and the NVIDIA driver. The catalog in
/usr/share/nisse/extras.d describes each one: where it comes from, its license
or terms, the repository and the pinned fingerprint of its signing key, and
the packages. The nisse-extras command installs what is ticked and removes what
is no longer ticked, and nothing else. None of these packages is in nisse's own
repository.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-extras

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-extras %{buildroot}%{_bindir}/nisse-extras
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_datadir}/nisse/choices.d/80-extras.toml
for sub in items repos terms; do
    install -dm 0755 %{buildroot}%{_datadir}/nisse/extras.d/$sub
    for f in %{nisse_root}/packaging/rpm/nisse-extras/extras.d/$sub/*; do
        install -pm 0644 "$f" %{buildroot}%{_datadir}/nisse/extras.d/$sub/
    done
done
install -pm 0644 %{nisse_root}/packaging/rpm/nisse-extras/extras.d/boards.pins %{buildroot}%{_datadir}/nisse/extras.d/boards.pins
install -Dpm 0755 %{SOURCE5} %{buildroot}%{_libexecdir}/nisse/nisse-fetch-board
install -Dpm 0644 %{SOURCE6} %{buildroot}%{_datadir}/nisse/choices.d/70-boards.toml
install -Dpm 0644 %{SOURCE7} %{buildroot}%{_sysconfdir}/profile.d/nisse-boards.sh
install -dm 0755 %{buildroot}%{_sharedstatedir}/nisse/extras
install -Dpm 0755 %{SOURCE8} %{buildroot}%{_libexecdir}/nisse/nisse-browser-setup
install -Dpm 0644 %{SOURCE9} %{buildroot}%{_datadir}/nisse/choices.d/85-browser.toml
install -Dpm 0644 %{SOURCE10} %{buildroot}%{_sysconfdir}/xdg/mimeapps.list
install -Dpm 0755 %{SOURCE2} %{buildroot}%{_libexecdir}/nisse/nisse-extras-retry
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_unitdir}/nisse-extras-retry.service
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_presetdir}/85-nisse-extras.preset
install -pm 0644 %{nisse_root}/packaging/rpm/nisse-extras/extras.d/ollama.pins %{buildroot}%{_datadir}/nisse/extras.d/ollama.pins
install -Dpm 0755 %{SOURCE11} %{buildroot}%{_libexecdir}/nisse/nisse-fetch-ollama
install -Dpm 0755 %{SOURCE12} %{buildroot}%{_libexecdir}/nisse/nisse-eye-setup
install -Dpm 0644 %{SOURCE13} %{buildroot}%{_datadir}/nisse/choices.d/82-eye.toml
install -Dpm 0644 %{SOURCE14} %{buildroot}%{_unitdir}/nisse-ollama.service
install -Dpm 0644 %{SOURCE15} %{buildroot}%{_sysusersdir}/nisse-ollama.conf
install -Dpm 0644 %{SOURCE16} %{buildroot}%{_unitdir}/nisse-eye-install.service
install -Dpm 0644 %{SOURCE17} %{buildroot}%{_datadir}/polkit-1/actions/org.nisse.eye.policy
install -Dpm 0644 %{SOURCE18} %{buildroot}%{_tmpfilesdir}/nisse-extras.conf

%post
%systemd_post nisse-extras-retry.service nisse-eye-install.service
%tmpfiles_create %{_tmpfilesdir}/nisse-extras.conf

%preun
# nisse-ollama.service is enabled at run time by nisse-fetch-ollama; removing the package stops and disables it too (review N-812d)
%systemd_preun nisse-extras-retry.service nisse-eye-install.service nisse-ollama.service

%postun
%systemd_postun_with_restart nisse-ollama.service

%files
%license licenses/LICENSE
%{_bindir}/nisse-extras
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/choices.d
%{_datadir}/nisse/choices.d/80-extras.toml
%{_datadir}/nisse/extras.d
%dir %{_sharedstatedir}/nisse
%dir %{_sharedstatedir}/nisse/extras
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-extras-retry
%{_libexecdir}/nisse/nisse-fetch-board
%{_libexecdir}/nisse/nisse-browser-setup
%{_datadir}/nisse/choices.d/85-browser.toml
%config(noreplace) %{_sysconfdir}/xdg/mimeapps.list
%{_datadir}/nisse/choices.d/70-boards.toml
%config(noreplace) %{_sysconfdir}/profile.d/nisse-boards.sh
%{_unitdir}/nisse-extras-retry.service
%{_presetdir}/85-nisse-extras.preset
%{_libexecdir}/nisse/nisse-fetch-ollama
%{_libexecdir}/nisse/nisse-eye-setup
%{_datadir}/nisse/choices.d/82-eye.toml
%{_unitdir}/nisse-ollama.service
%{_sysusersdir}/nisse-ollama.conf
%{_unitdir}/nisse-eye-install.service
%{_datadir}/polkit-1/actions/org.nisse.eye.policy
%{_tmpfilesdir}/nisse-extras.conf

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-16
- Notices have nisse's icon and not a blank page

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-15
- Tailscale (Fedora) and Cloudflare WARP (Cloudflare's own repository) join the options catalog for the Private Network step (N-928)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-14
- The Eye's first answer reads Cloud Model (the AI may not be Claude); its stored value is unchanged (N-901o)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-13
- The post-install script used a macro that does not exist (%%tmpfiles_create_post), left as text: exit 1, and RPM 6 failed the whole image install; now %%tmpfiles_create with the file

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- A folder for the Options page's Cancel request; the install reports its phase, amounts and log, and stops the item being installed when asked (N-901l)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- The Web Browser's Firefox and Google Chrome say which catalog item they need, so the Options page ticks it (N-901k)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- N-901j: no development board is ticked by default

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- Review N-812d: what the browser choice installs is kept, so the extras answer never removes it; ensure removes nothing; the retry no longer holds the boot targets and retries board tools too; nisse-ollama is stopped on removal

* Mon Dec 07 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- No "--" before the package names: dnf5 refuses it, so no option installed on a real machine (N-306i)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- One install or removal at a time (N-306h)
- Choosing Claude keeps the downloaded local model; Settings can remove it, with an administrator's password (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- The local eye is only switched on when its own service answers; somebody's own Ollama is left alone (N-621)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- The Eye choice at first boot: Claude, or a local model from Ollama's own build, accepted in setup and installed in the background (N-621)

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- The default web browser choice (Chromium, Firefox or Google Chrome, order 85): Firefox joins the catalog, `nisse-extras ensure` installs one option without touching the others, `nisse-browser-setup` installs the pick and makes it the default in /etc/xdg/mimeapps.list, which ships with Chromium as the default (N-507b)

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- The board families (ESP32, Arduino, Raspberry Pi Pico, STM32) as a second menu in the catalog (group boards), with the choice `boards` and a fetch script that checks every download against a pinned commit or checksum; ESP-IDF and the Pico SDK go in /opt, arduino-cli and picotool in /usr/local (N-514a)

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The options are no longer applied at boot (the extras choice says boot = false): a service that runs once the network is online, never before the login screen, applies them and sends a notice to whoever is at the screen when it is done or could not finish (N-507e)

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the nisse-extras command, the catalog of six options and the extras install choice (N-507d)
