// SPDX-License-Identifier: GPL-2.0-or-later
#include "SetupText.h"

#include <QCoreApplication>

QString setupSentence(const QString &claude)
{
    if (claude == QLatin1String("waiting-for-network"))
        return QCoreApplication::translate("DaemonClient", "Claude Code is not installed yet: waiting for a network connection. Until then you can ask below, and the local model on this computer answers.");
    if (claude == QLatin1String("failed"))
        return QCoreApplication::translate("DaemonClient", "Claude Code could not be installed yet. nisse keeps trying; check the network connection.");
    if (claude == QLatin1String("no-room"))
        return QCoreApplication::translate("DaemonClient", "Claude Code is not installed yet: there is not enough free space. nisse tries again every 2 minutes.");
    return QString();
}

QString windowsSentence(const QString &windows)
{
    if (windows == QLatin1String("preparing"))
        return QCoreApplication::translate("DaemonClient", "Getting ready for your first Windows program. This takes about a minute, once.");
    if (windows == QLatin1String("fixing"))
        return QCoreApplication::translate("DaemonClient", "This Windows program needs something added. nisse is adding it, then starting the program again.");
    if (windows.startsWith(QLatin1String("installing "))) {
        bool number = false;
        const int mb = windows.mid(11).toInt(&number);
        if (!number || mb < 0)
            return QString();
        const QString size = mb >= 1000 ? QStringLiteral("%1 GB").arg(mb / 1000.0, 0, 'f', 1) : QStringLiteral("%1 MB").arg(mb);
        return QCoreApplication::translate("DaemonClient", "A large Windows program is being installed: %1 so far. Its own window may stay empty meanwhile.").arg(size);
    }
    return QString();
}

int setupPollMs(int base, bool windowsBusy)
{
    return windowsBusy ? base / 3 : base;
}

QString setupLine(const QString &claude, const QString &windows)
{
    const QString c = setupSentence(claude);
    return c.isEmpty() ? windowsSentence(windows) : c;
}
