// SPDX-License-Identifier: GPL-2.0-or-later
#include "Policy.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace Policy
{
bool isLive(const QString &cmdline)
{
    // /proc/cmdline ends with a newline, so any white space separates the words
    return cmdline.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts).contains(QLatin1String("rd.live.image"));
}

QString stateDir()
{
    const QByteArray xdg = qgetenv("XDG_STATE_HOME");
    const QString base = xdg.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/state") : QString::fromLocal8Bit(xdg);
    return base + QStringLiteral("/nisse");
}

static QString marker(const QString &dir)
{
    return dir + QStringLiteral("/claude-setup-shown");
}

bool dismissed(const QString &dir)
{
    return QFile::exists(marker(dir));
}

void markDismissed(const QString &dir)
{
    QDir().mkpath(dir);
    QFile f(marker(dir));
    if (f.open(QIODevice::WriteOnly)) {
        f.write("shown\n");
    }
}

static QString tourMarker(const QString &dir)
{
    return dir + QStringLiteral("/welcome-tour-shown");
}

bool tourShown(const QString &dir)
{
    return QFile::exists(tourMarker(dir));
}

void markTourShown(const QString &dir)
{
    QDir().mkpath(dir);
    QFile f(tourMarker(dir));
    if (f.open(QIODevice::WriteOnly)) {
        f.write("shown\n");
    }
}

bool tourWanted(const QString &cmdline, const QString &dir)
{
    return !isLive(cmdline) && !tourShown(dir);
}

bool openAtLogin(const QString &cmdline, const QString &dir, const QString &claudeState)
{
    if (isLive(cmdline) || dismissed(dir) || !tourShown(dir)) {
        return false;
    }
    return claudeState == QLatin1String("missing") || claudeState == QLatin1String("signed-out");
}
}
