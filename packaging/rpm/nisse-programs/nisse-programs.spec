# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-programs
Version:        0.1
Release:        2%{?dist}
Summary:        Installed Programs: the list and what removing a program means
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cargo
BuildRequires:  gcc
Requires:       rpm
Requires:       polkit

%description
The programs a person can start, where each came from, and removing the ones the person installed. What came with nisse stays: it is recorded when this package is
first installed (/var/lib/nisse/system-packages), and nothing is offered for removal without that record.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-programs

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-programs %{buildroot}%{_bindir}/nisse-programs
install -d %{buildroot}%{_sharedstatedir}/nisse
: > %{buildroot}%{_sharedstatedir}/nisse/system-packages

%posttrans
# The first time only: this runs after the whole install transaction, so the list is everything that came with nisse (the image, or the installer's package set).
if [ ! -s %{_sharedstatedir}/nisse/system-packages ]; then
    mkdir -p %{_sharedstatedir}/nisse
    rpm -qa --qf '%%{NAME}\n' | sort -u > %{_sharedstatedir}/nisse/system-packages.tmp \
        && mv -f %{_sharedstatedir}/nisse/system-packages.tmp %{_sharedstatedir}/nisse/system-packages || true
    rm -f %{_sharedstatedir}/nisse/system-packages.tmp
fi

%files
%license licenses/LICENSE
%{_bindir}/nisse-programs
%ghost %config(noreplace) %{_sharedstatedir}/nisse/system-packages

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The Remove Program box has a margin on every side (N-901t)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Installed Programs backend: the list of programs, where each came from, and what removing one means; what came with nisse is recorded at the first install and stays (N-925c)
