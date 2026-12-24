# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-local-model
Version:        0.1
Release:        5%{?dist}
Summary:        The service for nisse's local model
License:        GPL-2.0-or-later
BuildArch:      noarch
URL:            https://github.com/rnix90/nisse
Requires:       nisse-ollama
Requires:       nisse-model-qwen3-vl
Requires:       systemd
BuildRequires:  systemd-rpm-macros
%{?systemd_requires}

Source1:        nisse-local-model.socket
Source2:        nisse-local-model-proxy.service
Source3:        nisse-local-model.service
Source4:        nisse-local-model-wait
Source5:        85-nisse-local-model.preset
Source6:        backends.toml
Source7:        nisse-local-model-proxy

%description
Starts nisse's local model only when something asks for it, on this computer's loopback address, and stops it after a quiet spell so it holds no
memory when nobody is asking.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_unitdir}/nisse-local-model.socket
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_unitdir}/nisse-local-model-proxy.service
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_unitdir}/nisse-local-model.service
install -Dpm 0755 %{SOURCE4} %{buildroot}%{_libexecdir}/nisse/nisse-local-model-wait
install -Dpm 0755 %{SOURCE7} %{buildroot}%{_libexecdir}/nisse/nisse-local-model-proxy
install -Dpm 0644 %{SOURCE5} %{buildroot}%{_presetdir}/85-nisse-local-model.preset
install -Dpm 0644 %{SOURCE6} %{buildroot}%{_sysconfdir}/nisse/backends.toml

%post
%systemd_post nisse-local-model.socket

%preun
%systemd_preun nisse-local-model.socket nisse-local-model-proxy.service nisse-local-model.service

%postun
%systemd_postun_with_restart nisse-local-model.socket

%files
%license licenses/LICENSE
%{_unitdir}/nisse-local-model.socket
%{_unitdir}/nisse-local-model-proxy.service
%{_unitdir}/nisse-local-model.service
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-local-model-wait
%{_libexecdir}/nisse/nisse-local-model-proxy
%{_presetdir}/85-nisse-local-model.preset
%config(noreplace) %{_sysconfdir}/nisse/backends.toml

%changelog
* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- The front door opens on a system with SELinux enforcing, which is every installed one: it was refused its port, so the local model never answered (N-923f)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- Units renamed nisse-local-model.* and port 11436: nisse-extras' optional GPU Local Model ships nisse-ollama.service and uses 11434, and the two could not be installed together (found by tests/rpm/test_no_file_conflicts.sh)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Ships /etc/nisse/backends.toml: the Max account plus the local model it steps down to when the internet is away (N-923d)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The server uses its own writable model folder linked to the baked-in files: Ollama 0.40 writes a metadata folder into its model folder and /usr is read-only

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- First build: the on-demand service of the local model (N-923c)
