// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

// The panel's sentence about the first-boot fetch of Claude Code, from the state the daemon reports (GetSetupStatus's
// "claude"); empty when there is nothing to say.
QString setupSentence(const QString &claude);

// What Windows programs are waiting for, from GetSetupStatus's "windows" ("preparing" while the first one builds the base Windows folder,
// "fixing" while a missing library is added); empty when nothing is, and for a word this panel does not know (N-927g).
QString windowsSentence(const QString &windows);

// The one line the panel shows: the Claude Code sentence when there is one, else the Windows sentence.
QString setupLine(const QString &claude, const QString &windows);
