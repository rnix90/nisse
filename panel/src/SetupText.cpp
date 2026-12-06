// SPDX-License-Identifier: GPL-2.0-or-later
#include "SetupText.h"

#include <QCoreApplication>

QString setupSentence(const QString &claude)
{
    if (claude == QLatin1String("waiting-for-network"))
        return QCoreApplication::translate("DaemonClient", "Claude Code is not installed yet: waiting for a network connection. nisse tries again every 2 minutes.");
    if (claude == QLatin1String("failed"))
        return QCoreApplication::translate("DaemonClient", "Claude Code could not be installed yet. nisse keeps trying; check the network connection.");
    if (claude == QLatin1String("no-room"))
        return QCoreApplication::translate("DaemonClient", "Claude Code is not installed yet: there is not enough free space. nisse tries again every 2 minutes.");
    return QString();
}
