# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Built straight from the repo tree with CMake; no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-welcome
Version:        0.1
Release:        15%{?dist}
Summary:        The welcome tour and the Claude Code setup window
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
Requires:       qt6-qtdeclarative
# the install step runs nisse-fetch-claude
Requires:       nisse-firstboot >= 0.1-4
# the tour's first page shows the nisse loves KDE sticker from here
Requires:       nisse-avatars
Recommends:     nisse-panel
# Other API Key: the key goes to the wallet through nisse-secrets
Requires:       nisse-daemon

Source1:        nisse-claude-setup.desktop
Source2:        nisse-claude-setup-autostart.desktop
Source3:        nisse-install-claude-code.desktop
Source4:        nisse-live-desktop.desktop
Source5:        nisse-live-desktop
Source6:        nisse-welcome-tour.desktop
Source7:        nisse-welcome-tour-autostart.desktop

%description
The welcome tour, a short window that opens once at the first login, and a
small window with three steps: install Claude Code, sign in to it, and see
that it is ready. It works without the nisse daemon or the panel. It opens by
itself at the first login while Claude Code is missing or signed out, once, and
by hand from the menu, from the panel's status line or from the live desktop.

%prep

%build
cmake -S %{nisse_root}/welcome -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=%{_prefix} -DCMAKE_SKIP_RPATH=ON
cmake --build build --target nisse-welcome

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 build/nisse-welcome %{buildroot}%{_bindir}/nisse-welcome
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_datadir}/applications/nisse-claude-setup.desktop
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-claude-setup-autostart.desktop
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_datadir}/nisse/live/nisse-install-claude-code.desktop
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-live-desktop.desktop
install -Dpm 0755 %{SOURCE5} %{buildroot}%{_libexecdir}/nisse/nisse-live-desktop
install -Dpm 0644 %{SOURCE6} %{buildroot}%{_datadir}/applications/nisse-welcome-tour.desktop
install -Dpm 0644 %{SOURCE7} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-welcome-tour-autostart.desktop

%files
%license licenses/LICENSE
%{_bindir}/nisse-welcome
%{_datadir}/applications/nisse-claude-setup.desktop
%{_datadir}/applications/nisse-welcome-tour.desktop
%{_sysconfdir}/xdg/autostart/nisse-welcome-tour-autostart.desktop
%{_sysconfdir}/xdg/autostart/nisse-claude-setup-autostart.desktop
%{_sysconfdir}/xdg/autostart/nisse-live-desktop.desktop
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/live
%{_datadir}/nisse/live/nisse-install-claude-code.desktop
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-live-desktop

%changelog
* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-15
- The live session does not lock itself: after five idle minutes it asked for the password of a person who has none

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-14
- Other API Key takes a provider with only an OpenAI-style address (N-921j)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-13
- Other API Key has its own first-login step in the Set Up Your AI window: address, model and key; the key goes to the wallet, the backend into the person's backends file (N-921g)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- The setup window follows the provider picked at setup (N-921g): Claude keeps its own window; OpenAI, xAI Grok Build and Google get "Set Up Your AI" (install through nisse-fetch-provider, sign-in in a terminal window), Other API Key and the local model say where to go

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- The tour's paragraph scrolls, and the window never goes below what the page needs, so More Info can no longer run into the button below it; a Paste button beside the sign-in code box (N-901o)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- The tour has an About nisse and Fedora page with the Fedora notice, and its first page no longer calls nisse Fedora Linux (N-902a)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- The tour has a page on setting the computer up from a description, under Setup in the panel's Settings (N-708)

* Mon Dec 07 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- A wrong or refused sign-in code says so, in the current Claude Code CLI's wording too (N-515f)
- The setup window does not open beside the welcome tour at the first login (N-515g)

* Mon Dec 07 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- The live session switches the wallet off even when KDE has already written its own kwalletrc (N-515e)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- The welcome tour shows one short line per page; the rest is behind More Info (N-518a)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- The Claude Code window says when there is not enough free space, before downloading, and offers Try Again (N-515d)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- The live session switches the wallet off for the live person, who has no password, so the first browser start opens no wallet wizard (N-515e)

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Live media is recognised when rd.live.image is the last word of /proc/cmdline (it ends with a newline): the tour and the setup window no longer open by themselves on the live desktop

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The welcome tour: six pages in a window that opens once at the first login (never on live media), a menu entry to open it again, and the nisse loves KDE sticker on its first page (N-515); the setup window now waits until the tour was shown

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the Claude Code setup window (install, sign in, ready), its login autostart and the live desktop's Install Claude Code icon (N-515c, N-515a)
