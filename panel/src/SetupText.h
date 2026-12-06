// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

// The panel's sentence about the first-boot fetch of Claude Code, from the state the daemon reports (GetSetupStatus's
// "claude"); empty when there is nothing to say.
QString setupSentence(const QString &claude);
