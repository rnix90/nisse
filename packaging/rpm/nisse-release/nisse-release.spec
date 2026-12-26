# SPDX-License-Identifier: MIT
# Derived from Fedora's generic-release 44-0.2 spec (MIT). See README.md.
%{!?fedora_release:%global fedora_release 44}
# nisse's own product version (build/PRODUCT_VERSION): what the system calls itself. The RPM Version and VERSION_ID stay the
# Fedora base release, because dnf's releasever, the COPR plugin and the %%fedora macro are derived from them.
%{!?nisse_product:%global nisse_product 0.2}
%global release_name nisse

Name:           nisse-release
Version:        %{fedora_release}
Release:        11%{?dist}
Summary:        nisse release files
License:        MIT
BuildArch:      noarch

Source0:        LICENSE
Source1:        85-display-manager.preset
Source2:        90-default.preset
Source3:        99-default-disable.preset
Source4:        90-default-user.preset
Source5:        channel
Source6:        nisse-stable.repo
Source7:        nisse-daily.repo
Source8:        80-nisse-desktop.preset
Source9:        nisse-channel
Source10:       FEDORA-NOTICE
Source11:       RPM-GPG-KEY-nisse-daily

Provides:       nisse-release = %{version}-%{release}
Provides:       nisse-release-variant = %{version}-%{release}
Provides:       nisse-release-identity = %{version}-%{release}
# Only one release package may own the system identity.
Conflicts:      system-release
Provides:       system-release
Provides:       system-release(%{version})
Conflicts:      fedora-release
Conflicts:      fedora-release-identity
Conflicts:      generic-release
Requires:       nisse-release-common = %{version}-%{release}

%description
Release files that identify the system as nisse. nisse is built from modified
Fedora Materials and is not provided or supported by the Fedora Project. This
package replaces the trademarked fedora-release package.

%package common
Summary:        nisse release files common to every install
Requires:       nisse-release-variant = %{version}-%{release}
Requires:       fedora-repos(%{version})
Conflicts:      fedora-release-common
Conflicts:      generic-release-common

%description common
Release files, systemd presets, the nisse update channel file and the
nisse repository definitions.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{SOURCE0} licenses/LICENSE
install -d %{buildroot}%{_prefix}/lib %{buildroot}%{_sysconfdir}
echo "nisse release %{nisse_product} (%{release_name})" > %{buildroot}%{_prefix}/lib/fedora-release
echo "cpe:/o:nisse:nisse:%{nisse_product}" > %{buildroot}%{_prefix}/lib/system-release-cpe
ln -s ../usr/lib/fedora-release %{buildroot}%{_sysconfdir}/fedora-release
ln -s ../usr/lib/system-release-cpe %{buildroot}%{_sysconfdir}/system-release-cpe
ln -s fedora-release %{buildroot}%{_sysconfdir}/redhat-release
ln -s fedora-release %{buildroot}%{_sysconfdir}/system-release

cat > %{buildroot}%{_prefix}/lib/os-release <<EOF
NAME="nisse"
VERSION="%{nisse_product}"
ID=nisse
ID_LIKE="fedora"
VERSION_ID=%{version}
BUILD_ID=%{nisse_product}
PRETTY_NAME="nisse %{nisse_product}"
ANSI_COLOR="0;34"
LOGO=distributor-logo-nisse
CPE_NAME="cpe:/o:nisse:nisse:%{nisse_product}"
DEFAULT_HOSTNAME=nisse
HOME_URL="https://github.com/rnix90/nisse"
BUG_REPORT_URL="https://github.com/rnix90/nisse/issues"
SUPPORT_URL="https://github.com/rnix90/nisse"
EOF
ln -s ../usr/lib/os-release %{buildroot}%{_sysconfdir}/os-release

printf '\\S\nKernel \\r on an \\m (\\l)\n\n' > %{buildroot}%{_prefix}/lib/issue
ln -s ../usr/lib/issue %{buildroot}%{_sysconfdir}/issue
printf '\\S\nKernel \\r on an \\m (\\l)\n' > %{buildroot}%{_prefix}/lib/issue.net
ln -s ../usr/lib/issue.net %{buildroot}%{_sysconfdir}/issue.net

install -d -m 755 %{buildroot}%{_rpmconfigdir}/macros.d
cat > %{buildroot}%{_rpmconfigdir}/macros.d/macros.dist <<EOF
# dist macros.
%%fedora                %{fedora_release}
%%dist                %%{?distprefix}.fc%{fedora_release}%%{?with_bootstrap:~bootstrap}
%%fc%{fedora_release}                1
EOF

install -Dm0644 %{SOURCE1} %{SOURCE2} %{SOURCE3} %{SOURCE8} -t %{buildroot}%{_prefix}/lib/systemd/system-preset/
install -Dm0644 %{SOURCE4} -t %{buildroot}%{_prefix}/lib/systemd/user-preset/

install -Dm0644 %{SOURCE5} %{buildroot}%{_sysconfdir}/nisse/channel
# Shared by nisse-hw, nisse-daemon and later packages: this package owns the directory itself.
install -d %{buildroot}%{_datadir}/nisse
install -pm 0644 %{SOURCE10} %{buildroot}%{_datadir}/nisse/FEDORA-NOTICE

# dnf5's copr plugin derives the COPR chroot from os-release ID ("nisse-44"); point it at Fedora's chroots instead.
install -d %{buildroot}%{_sysconfdir}/dnf/plugins
cat > %{buildroot}%{_sysconfdir}/dnf/plugins/copr.vendor.conf <<EOF
[main]
distribution = fedora
releasever = %{fedora_release}
EOF
install -Dm0644 %{SOURCE6} %{SOURCE7} -t %{buildroot}%{_sysconfdir}/yum.repos.d/
install -Dm0755 %{SOURCE9} %{buildroot}%{_bindir}/nisse-channel
install -Dm0644 %{SOURCE11} %{buildroot}%{_sysconfdir}/pki/rpm-gpg/RPM-GPG-KEY-nisse-daily

%files
%license licenses/LICENSE
%{_prefix}/lib/os-release

%files common
%license licenses/LICENSE
%{_prefix}/lib/fedora-release
%{_prefix}/lib/system-release-cpe
%{_sysconfdir}/os-release
%{_sysconfdir}/fedora-release
%{_sysconfdir}/redhat-release
%{_sysconfdir}/system-release
%{_sysconfdir}/system-release-cpe
%attr(0644,root,root) %{_prefix}/lib/issue
%config(noreplace) %{_sysconfdir}/issue
%attr(0644,root,root) %{_prefix}/lib/issue.net
%config(noreplace) %{_sysconfdir}/issue.net
%attr(0644,root,root) %{_rpmconfigdir}/macros.d/macros.dist
%dir %{_prefix}/lib/systemd/user-preset/
%{_prefix}/lib/systemd/user-preset/90-default-user.preset
%dir %{_prefix}/lib/systemd/system-preset/
%{_prefix}/lib/systemd/system-preset/85-display-manager.preset
%{_prefix}/lib/systemd/system-preset/90-default.preset
%{_prefix}/lib/systemd/system-preset/99-default-disable.preset
%{_prefix}/lib/systemd/system-preset/80-nisse-desktop.preset
%dir %{_sysconfdir}/nisse
%dir %{_datadir}/nisse
%{_datadir}/nisse/FEDORA-NOTICE
%config(noreplace) %{_sysconfdir}/nisse/channel
%config(noreplace) %{_sysconfdir}/dnf/plugins/copr.vendor.conf
%config(noreplace) %{_sysconfdir}/yum.repos.d/nisse-stable.repo
%config(noreplace) %{_sysconfdir}/yum.repos.d/nisse-daily.repo
%{_bindir}/nisse-channel
%{_sysconfdir}/pki/rpm-gpg/RPM-GPG-KEY-nisse-daily

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - %{fedora_release}-11
- The daily channel is real: its address, its key, and every signature check on; until the first stable release a computer follows daily (N-904b, N-905)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - %{fedora_release}-10
- The description's lines are short enough for rpmlint

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 44-9
- Ships the Fedora notice as /usr/share/nisse/FEDORA-NOTICE (the welcome tour's about page says the same words) (N-902a)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 44-8
- The description now says nisse is built from modified Fedora Materials and is not provided or supported by the Fedora Project (N-902)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 44-7
- nisse-channel switches the followed channel and its repo; a repo still at the placeholder host stays off (N-705)

* Wed Nov 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 44-6
- nisse's own product version (0.2) in os-release, fedora-release and the CPE name; VERSION_ID and the RPM Version stay the Fedora base

* Mon Nov 02 2026 Bert <266182601+rnix90@users.noreply.github.com> - 44-5
- sshd.service is off by default (opt-in); SUPPORT_URL points at the repository (Discussions are not enabled)

* Mon Nov 02 2026 Bert <266182601+rnix90@users.noreply.github.com> - 44-4
- Adopt Fedora's own system and user presets (fedora-release-common 44-18); deviations stay in 80-nisse-desktop.preset

* Mon Nov 02 2026 Bert <266182601+rnix90@users.noreply.github.com> - 44-3
- os-release gains DEFAULT_HOSTNAME, HOME_URL, BUG_REPORT_URL and SUPPORT_URL; this package owns /usr/share/nisse

* Thu Oct 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 44-2
- Enable livesys.service and livesys-late.service so live media gets a live user and autologin

* Thu Oct 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 44-1
- Initial nisse release package, derived from generic-release 44-0.2
