# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-mounts
Version:        0.1
Release:        2%{?dist}
Summary:        Network drives: Windows shares and NFS exports mounted on first use
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cargo
BuildRequires:  gcc
Requires:       cifs-utils
Requires:       nfs-utils
Requires:       polkit
Requires:       systemd
Requires:       util-linux

%description
Maps a Windows share or an NFS export to a folder under /mnt/nisse, mounted by systemd the first time something uses it, so a server that is away never holds the
boot up. The files look like the person's own and the server decides what is allowed. A login goes in a file only root can read. The Map Network Drive window and the
drive letters of the Windows-like Experience are built on it.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-mounts

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-mounts %{buildroot}%{_bindir}/nisse-mounts
install -d -m 0755 %{buildroot}%{_sysconfdir}/nisse/mounts.d
install -d -m 0755 %{buildroot}/mnt/nisse

%files
%license licenses/LICENSE
%{_bindir}/nisse-mounts
%dir %{_sysconfdir}/nisse/mounts.d
%dir /mnt/nisse

%changelog
* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- export and import: every drive with its login for an answers file, made again for the importing person (N-929)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Network drives: add, list, remove and apply for Windows shares and NFS exports, mounted on first use by systemd, logins in a root-only file (N-901q, N-929)
