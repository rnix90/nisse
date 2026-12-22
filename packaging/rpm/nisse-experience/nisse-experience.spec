# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-experience
Version:        0.1
Release:        1%{?dist}
Summary:        The Windows-like and Unix-like experiences
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cargo
BuildRequires:  gcc

%description
Two experiences for the same computer: the Windows-like Experience and the Unix-like Experience (nisse as it is). The install choice sets the computer's
default, each person can pick their own in Settings, and at every login the features of the experience are switched on or off through the hooks in
/usr/libexec/nisse/experience.d.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-experience

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-experience %{buildroot}%{_bindir}/nisse-experience
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-experience/choice-experience.toml %{buildroot}%{_datadir}/nisse/choices.d/20-experience.toml
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-experience/nisse-experience.desktop %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-experience.desktop
install -d %{buildroot}%{_libexecdir}/nisse/experience.d

%files
%license licenses/LICENSE
%{_bindir}/nisse-experience
%dir %{_datadir}/nisse/choices.d
%{_datadir}/nisse/choices.d/20-experience.toml
%{_sysconfdir}/xdg/autostart/nisse-experience.desktop
%dir %{_libexecdir}/nisse/experience.d

%changelog
* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- The Windows-like and Unix-like experiences: the install choice, a person's own choice that wins, and the login hook folder (N-925a)
