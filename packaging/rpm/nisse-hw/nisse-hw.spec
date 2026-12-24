# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-hw
Version:        0.1
Release:        5%{?dist}
Summary:        nisse hardware detection and kernel routing
License:        GPL-2.0-or-later
BuildArch:      noarch
BuildRequires:  python3-devel
BuildRequires:  systemd-rpm-macros
Requires:       python3
Requires:       dnf5-plugins
Requires:       nisse-release-common
# the RPM Fusion key the pre-T2 Mac profile imports before it installs RPM Fusion's release package
Requires:       distribution-gpg-keys
# the notice about a Secure Boot enrollment
Requires:       kdialog
%{?systemd_requires}

Source1:        nisse-hwroute.service
Source2:        81-nisse-hw.preset
Source3:        nisse-hwroute-report.service
Source4:        90-nisse-hwroute.ks
Source5:        linux-surface.repo
Source6:        nisse-hw-notice
Source7:        nisse-hw-notice.desktop

%description
Detects Surface and Intel MacBook hardware from DMI and PCI data and installs
the matching kernel and drivers. The Anaconda installer runs it after an
install, a service on installed systems retries until the packages are in, and
live sessions print what would be installed.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -d %{buildroot}%{python3_sitelib}/nisse_hw
install -pm 0644 %{nisse_root}/hw/nisse_hw/*.py %{buildroot}%{python3_sitelib}/nisse_hw/
install -Dpm 0644 %{nisse_root}/hw/nisse_hw/profiles.toml %{buildroot}%{_datadir}/nisse/hw/profiles.toml
install -Dpm 0644 %{SOURCE5} %{buildroot}%{_datadir}/nisse/hw/linux-surface.repo
install -Dpm 0644 %{nisse_root}/tools/rpm/surface.asc %{buildroot}%{_datadir}/nisse/hw/surface.asc
install -Dpm 0755 %{SOURCE6} %{buildroot}%{_libexecdir}/nisse/nisse-hw-notice
install -Dpm 0644 %{SOURCE7} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-hw-notice.desktop
install -d %{buildroot}%{_bindir}
cat > %{buildroot}%{_bindir}/nisse-hwroute <<'PY'
#!/usr/bin/python3
import sys

from nisse_hw.route import main

sys.exit(main())
PY
chmod 0755 %{buildroot}%{_bindir}/nisse-hwroute
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_unitdir}/nisse-hwroute.service
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_presetdir}/81-nisse-hw.preset
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_unitdir}/nisse-hwroute-report.service
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_datadir}/anaconda/post-scripts/90-nisse-hwroute.ks

%post
%systemd_post nisse-hwroute.service nisse-hwroute-report.service

%preun
%systemd_preun nisse-hwroute.service nisse-hwroute-report.service

%files
%license licenses/LICENSE
%{python3_sitelib}/nisse_hw/
%{_datadir}/nisse/hw/
%{_bindir}/nisse-hwroute
%{_libexecdir}/nisse/nisse-hw-notice
%config(noreplace) %{_sysconfdir}/xdg/autostart/nisse-hw-notice.desktop
%{_unitdir}/nisse-hwroute.service
%{_unitdir}/nisse-hwroute-report.service
%{_presetdir}/81-nisse-hw.preset
%{_datadir}/anaconda/post-scripts/90-nisse-hwroute.ks

%changelog
* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- A Surface with Secure Boot on gets its kernel: the person enrolls linux-surface's certificate once, explained at the first login, and the kernel is installed after that; linux-surface's key is pinned (N-910b)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- The pre-T2 Mac route checks RPM Fusion's signature, and hwroute no longer holds the boot targets (review N-812d)

* Mon Nov 02 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Stop owning /usr/share/nisse (nisse-release-common does) and require that package

* Mon Nov 02 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- nisse-hwroute reports one line for errors, stops after a bounded number of failed runs per boot (--retry resets)

* Thu Oct 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package
