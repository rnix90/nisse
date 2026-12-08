// SPDX-License-Identifier: GPL-2.0-or-later
// When the Claude Code setup window opens by itself at login (N-515c): never on live media, never twice, and only while Claude Code is missing
// or signed out. Opened by hand (the launcher, the panel's status line, the tour) it ignores all of this.
#pragma once

#include <QString>

namespace Policy
{
// The kernel command line of live media carries rd.live.image.
bool isLive(const QString &cmdline);
// $XDG_STATE_HOME/nisse, or ~/.local/state/nisse.
QString stateDir();
bool dismissed(const QString &stateDir);
void markDismissed(const QString &stateDir);
// The welcome tour (N-515): opens once at the first login, never on live media. The setup window waits until the tour has been shown, so a
// person never gets two windows at once at the first login. Both start together at that login, so the tour's marker holds the boot it
// was written in (N-515g) and the setup window does not open in that boot, however late it decides.
bool tourShown(const QString &stateDir);
void markTourShown(const QString &stateDir, const QString &boot = QString());
bool tourWanted(const QString &cmdline, const QString &stateDir);
// This boot's id (/proc/sys/kernel/random/boot_id), or an empty string where there is none.
QString bootId();
// claudeState is ClaudeSetup::state(): only "missing" and "signed-out" want the window. boot is bootId(); empty skips the boot check.
bool openAtLogin(const QString &cmdline, const QString &stateDir, const QString &claudeState, const QString &boot = QString());
}
