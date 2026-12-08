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

void markTourShown(const QString &dir, const QString &boot)
{
    QDir().mkpath(dir);
    QFile f(tourMarker(dir));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(boot.isEmpty() ? QByteArray("shown\n") : boot.toLatin1() + '\n');
    }
}

bool tourWanted(const QString &cmdline, const QString &dir)
{
    return !isLive(cmdline) && !tourShown(dir);
}

QString bootId()
{
    QFile f(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString();
}

static QString tourBoot(const QString &dir)
{
    QFile f(tourMarker(dir));
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString();
}

bool openAtLogin(const QString &cmdline, const QString &dir, const QString &claudeState, const QString &boot)
{
    if (isLive(cmdline) || dismissed(dir) || !tourShown(dir)) {
        return false;
    }
    if (!boot.isEmpty() && tourBoot(dir) == boot) {
        return false;   // the tour was shown in this boot: it covers Claude Code itself (N-515g)
    }
    return claudeState == QLatin1String("missing") || claudeState == QLatin1String("signed-out");
}
}
