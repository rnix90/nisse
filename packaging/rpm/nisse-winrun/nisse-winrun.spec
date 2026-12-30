# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-winrun
Version:        0.1
Release:        12%{?dist}
Summary:        Starts Windows programs with a double-click
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cargo
BuildRequires:  gcc
Requires:       nisse-wine
Requires:       libnotify
Requires:       kdialog
Requires:       winetricks
Requires:       curl
Requires:       vulkan-tools
# stands in for the Segoe UI that pages in Windows programs ask for (windows-recipes.toml)
Requires:       open-sans-fonts

%description
A double-click on a Windows program (.exe, .msi, .lnk or .bat) starts it in its own Wine folder, made from one clean copy, with nothing to ask. It remembers
which way of running a program worked last. A problem is said in one sentence.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-winrun

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-win-run %{buildroot}%{_bindir}/nisse-win-run
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-winrun/nisse-win-run.desktop %{buildroot}%{_datadir}/applications/nisse-win-run.desktop
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-winrun/windows-cannot-work.toml %{buildroot}%{_datadir}/nisse/windows-cannot-work.toml
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-winrun/windows-fixes.toml %{buildroot}%{_datadir}/nisse/windows-fixes.toml
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-winrun/windows-recipes.toml %{buildroot}%{_datadir}/nisse/windows-recipes.toml
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-winrun/kde-mimeapps.list %{buildroot}%{_sysconfdir}/xdg/kde-mimeapps.list

%files
%license licenses/LICENSE
%{_bindir}/nisse-win-run
%{_datadir}/applications/nisse-win-run.desktop
%{_datadir}/nisse/windows-cannot-work.toml
%{_datadir}/nisse/windows-fixes.toml
%{_datadir}/nisse/windows-recipes.toml
%config(noreplace) %{_sysconfdir}/xdg/kde-mimeapps.list

%changelog
* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- Programs on nisse's Wine draw with nisse's own DXVK where that is installed (N-927q)
- A recipe can turn DirectComposition off for a program that looks wrong with it (N-927q)

* Tue Dec 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- The new Outlook: a double-click on its installer, or on its .msix package, installs it from Microsoft's own package (N-927m)
- A program is known by its own name, not by that of a library packed into it (N-927m)
- A Wine that waits for an answer nobody can give no longer holds up a program without end (N-927m)
- On a computer without a graphics card programs on nisse's Wine draw with nisse's software one, where that is installed (N-927o)

* Mon Dec 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- Microsoft Teams: a double-click on its installer, or on its .msix package, installs it from Microsoft's own package, whose signature and files are checked (N-927m)
- It is in the menu, opens meeting links, looks for a newer version once a day while it runs, and goes back to the one before when the new one does not start (N-927m)

* Sun Dec 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- Every engine has its own copy of a program's Windows folder: Proton no longer changes the one a program works in under Wine (N-927k)
- Programs start with nisse's own Wine where that is installed (N-927k)
- What a Windows program puts into the menu starts through nisse, with the engine and the folder it was installed with (N-927k)
- Recipes: what a few programs need before their first start; the first is Microsoft Office (N-927k)
- An installer that was stopped halfway goes on with the same engine, not from the start with another one (N-927l)
- A known program that stopped is named, and nothing is said about games (N-927l)
- With a real graphics card a program on nisse's Wine draws with DXVK; Office's text and icons need it (N-927l)

* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- The libraries .NET (Wine Mono) needs are put into a program's Windows folder: no .NET program started before (N-927h)
- Proton-GE is taken from /opt/nisse/proton: from under /usr it could not start anything (N-927h)
- The doctor also acts when Wine's own version of a library lacks a function the program calls
- A failed program always says so, in AI Native too; the log keeps every try; nobody is asked to send it to a cloud AI that nobody is signed in to

* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- Notices have nisse's icon and not a blank page

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- The doctor's AI part: when no rule fits, the Local Model (else, after the person's yes, the Claude CLI) may name one fix of the list; everything else is no fix (N-927i)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- A Proton launch no longer sets UMU_RUNTIME_UPDATE=0: the Steam Runtime is not shipped, umu downloads it on the first Proton launch (question 13)
- A program that stopped with an error and matched no list entry gets one general sentence about anti-cheat in its notice (question 1)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- The compatibility doctor: windows-fixes.toml (13 winetricks fixes for a library the log says was not found), made inside the program's own prefix as the person, kept only if the program then works, every step in the audit log (N-927e)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- The list of what cannot work here (windows-cannot-work.toml, empty until it is read from a maintained source): a blocking entry refuses a program with a plain sentence and starts nothing, an advisory one explains a failure (N-927f)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The runner rule and the feedback loop: the runner that worked last, switching after two failures in a row, and one retry under the other runner for a program that has never worked under the first (N-927d)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- First build: nisse-win-run, the default for .exe, .msi, .lnk and .bat files (N-927c)
