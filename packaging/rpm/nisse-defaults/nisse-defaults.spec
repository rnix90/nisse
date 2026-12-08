# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-defaults
Version:        0.2
Release:        6%{?dist}
Summary:        The approved nisse desktop defaults for new users
License:        GPL-2.0-or-later
BuildArch:      noarch
Requires:       kwin-common
Requires:       kde-settings
Requires:       nisse-theme = %{version}
Requires:       nisse-release-common

Source1:        nisse-hide-launchers
Source2:        nisse-rebrand

%description
The system defaults for the nisse desktop that Fedora and Plasma do not already
set: Night Light on, following the automatic day-night schedule, at 4500 K, and
the nisse terminal profile as the default. The one mail suite program that
starts at login (Calendar Reminders) is turned off, and a file trigger hides
the launcher entries of packages that stay on the disk because something
requires them. A second file trigger rewords a few upstream descriptions that
read as the name of the system itself.
Every other approved default is Fedora's or Plasma's own value, kept on purpose,
and is checked by the image tests. The approved list is in the source tree.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -d %{buildroot}%{_sysconfdir}/xdg
install -pm 0644 %{nisse_root}/assets/defaults/xdg/kwinrc %{buildroot}%{_sysconfdir}/xdg/kwinrc
install -d %{buildroot}%{_datadir}/kde-settings/kde-profile/default/xdg
install -pm 0644 %{nisse_root}/assets/defaults/xdg/konsolerc %{buildroot}%{_datadir}/kde-settings/kde-profile/default/xdg/konsolerc
install -pm 0644 %{nisse_root}/assets/defaults/xdg/kalendaracrc %{buildroot}%{_sysconfdir}/xdg/kalendaracrc
install -pm 0644 %{nisse_root}/assets/defaults/xdg/kmail2rc %{buildroot}%{_sysconfdir}/xdg/kmail2rc
install -Dpm 0644 %{nisse_root}/assets/defaults/hidden-launchers.txt %{buildroot}%{_datadir}/nisse/hidden-launchers.txt
install -Dpm 0755 %{SOURCE1} %{buildroot}%{_libexecdir}/nisse-hide-launchers
install -Dpm 0644 %{nisse_root}/assets/defaults/rebrand.txt %{buildroot}%{_datadir}/nisse/rebrand.txt
install -Dpm 0755 %{SOURCE2} %{buildroot}%{_libexecdir}/nisse-rebrand

%transfiletriggerin -- %{_datadir}/applications
# both helpers read the same list of paths
list="$(mktemp)"
cat > "$list"
%{_libexecdir}/nisse-hide-launchers < "$list"
%{_libexecdir}/nisse-rebrand < "$list"
rm -f "$list"

%transfiletriggerin -- %{_datadir}/metainfo
%{_libexecdir}/nisse-rebrand

%files
%license licenses/LICENSE
%config(noreplace) %{_sysconfdir}/xdg/kwinrc
%config(noreplace) %{_sysconfdir}/xdg/kalendaracrc
%config(noreplace) %{_sysconfdir}/xdg/kmail2rc
%{_datadir}/nisse/hidden-launchers.txt
%{_libexecdir}/nisse-hide-launchers
%{_datadir}/nisse/rebrand.txt
%{_libexecdir}/nisse-rebrand
%config(noreplace) %{_datadir}/kde-settings/kde-profile/default/xdg/konsolerc

%changelog
* Tue Dec 08 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-6
- KMail reads mail in the light Ember scheme again, its icons now readable, and without the version nag (N-510a)

* Tue Dec 08 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-5
- Seven upstream texts that read as the system's own name are reworded by a file trigger (N-516c)

* Mon Dec 07 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-4
- KMail's light scheme is taken out again: its toolbar icons stayed near-white on light (Bert: dark until fixed, N-510a)

* Mon Dec 07 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-3
- N-510: KMail reads mail in the light Ember scheme (system kmail2rc, ColorScheme=NisseEmberLight)

* Thu Nov 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-2
- N-508: Calendar Reminders does not autostart (system kalendaracrc); a file trigger hides launcher entries of kept packages

* Fri Nov 13 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-1
- Initial package: Night Light on with the automatic schedule at 4500 K
