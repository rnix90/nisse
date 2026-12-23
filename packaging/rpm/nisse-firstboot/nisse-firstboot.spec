# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-firstboot
Version:        0.1
Release:        7%{?dist}
Summary:        First-boot jobs: fetch Claude Code, add the Flathub remote
License:        GPL-2.0-or-later
BuildArch:      noarch
BuildRequires:  systemd-rpm-macros
Requires:       curl
Requires:       flatpak
# nisse-fetch-claude: df (the room check), mktemp
Requires:       coreutils
%{?systemd_requires}

Source0:        nisse-fetch-claude
Source1:        nisse-fetch-claude.service
Source2:        81-nisse-firstboot.preset
Source3:        nisse-flatpak-remotes
Source4:        nisse-flatpak-remotes.service
Source5:        82-nisse-flatpak.preset
Source6:        nisse-fetch-provider
Source7:        nisse-provider-setup
Source8:        choice-provider.toml

%description
A user service that downloads Claude Code with Anthropic's own installer the
first time a user logs in, and keeps trying until the network is up. Claude
Code is proprietary and is never part of the nisse image. A system service adds
the Flathub Flatpak remote once the network is up. Neither runs on live media.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{SOURCE0} %{buildroot}%{_bindir}/nisse-fetch-claude
install -Dpm 0755 %{SOURCE6} %{buildroot}%{_bindir}/nisse-fetch-provider
install -Dpm 0755 %{SOURCE7} %{buildroot}%{_libexecdir}/nisse/nisse-provider-setup
install -Dpm 0644 %{SOURCE8} %{buildroot}%{_datadir}/nisse/choices.d/79-provider.toml
for p in claude openai google xai api local; do
    install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-firstboot/providers/$p.toml %{buildroot}%{_datadir}/nisse/providers/$p.toml
done
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_userunitdir}/nisse-fetch-claude.service
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_userpresetdir}/81-nisse-firstboot.preset
install -Dpm 0755 %{SOURCE3} %{buildroot}%{_bindir}/nisse-flatpak-remotes
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_unitdir}/nisse-flatpak-remotes.service
install -Dpm 0644 %{SOURCE5} %{buildroot}%{_presetdir}/82-nisse-flatpak.preset

%post
%systemd_user_post nisse-fetch-claude.service
%systemd_post nisse-flatpak-remotes.service

%preun
%systemd_user_preun nisse-fetch-claude.service
%systemd_preun nisse-flatpak-remotes.service

%files
%license licenses/LICENSE
%{_bindir}/nisse-fetch-claude
%{_bindir}/nisse-fetch-provider
%{_libexecdir}/nisse/nisse-provider-setup
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/choices.d
%{_datadir}/nisse/choices.d/79-provider.toml
%{_datadir}/nisse/providers
%{_userunitdir}/nisse-fetch-claude.service
%{_userpresetdir}/81-nisse-firstboot.preset
%{_bindir}/nisse-flatpak-remotes
%{_unitdir}/nisse-flatpak-remotes.service
%{_presetdir}/82-nisse-flatpak.preset

%changelog
* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- The setup page's AI provider choice (N-921g): nisse-provider-setup writes the pick's template as the system backends file and remembers the pick; the manifest carries each vendor's notice and terms

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- nisse-fetch-provider codex|grok: installs another provider's program from its vendor's own installer into the person's home, with the same exit codes and status file as nisse-fetch-claude (N-921i)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- The Claude Code fetch stops retrying a failure that a retry cannot mend (exit 1 or 73) (review N-812d)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- nisse-fetch-claude checks the free space against the size in Anthropic's release manifest before downloading, and says what it needs (exit 73, status no-room); a live session gives the installer's cache to TMPDIR, so Claude Code fits beside the small home disk (N-515d)

* Mon Nov 02 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- nisse-flatpak-remotes fetches the real .flatpakrepo to check connectivity, so a captive portal means retry later

* Mon Nov 02 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- Skip the Claude fetch on live media; add the Flathub Flatpak remote at first boot (system service, retries offline)

* Thu Oct 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package
