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
// claudeState is ClaudeSetup::state(): only "missing" and "signed-out" want the window.
bool openAtLogin(const QString &cmdline, const QString &stateDir, const QString &claudeState);
}
