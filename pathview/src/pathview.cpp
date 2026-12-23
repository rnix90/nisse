// SPDX-License-Identifier: GPL-2.0-or-later
#include "pathview.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

namespace Nisse
{
namespace PathView
{
namespace
{
constexpr int ProgramWaitMs = 3000;
const QString thisPc = QStringLiteral("This PC");

QString backslashed(QString rest)
{
    rest.replace(QLatin1Char('/'), QLatin1Char('\\'));
    return rest;
}

bool under(const QString &path, const QString &base)
{
    return path == base || path.startsWith(base + QLatin1Char('/'));
}

// "a\b/c" as "/a/b/c" pieces, without empty ones
QString forwardSlashed(const QString &rest)
{
    const QString slashed = QString(rest).replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QStringList parts = slashed.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return QString();
    // a separator the person typed at the end stays: a folder box shows /home/me/Music/ and reads it back
    return QLatin1Char('/') + parts.join(QLatin1Char('/')) + (slashed.endsWith(QLatin1Char('/')) ? QStringLiteral("/") : QString());
}

QString trimmedWord(const QString &path)
{
    QFile f(path);
    if (path.isEmpty() || !f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readLine(64)).trimmed();
}
}

QVector<Drive> parseDrives(const QByteArray &output)
{
    QVector<Drive> drives;
    for (const QString &line : QString::fromUtf8(output).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.size() < 3 || !line[0].isLetter() || line[1] != QLatin1Char(':'))
            continue;
        // "D: Data (D:) /mnt/data": the mount is what follows "(D:) ", and it may hold spaces
        const QString marker = QStringLiteral("(%1:) ").arg(line[0]);
        const int at = line.indexOf(marker);
        if (at < 0)
            continue;
        drives.append({line[0].toUpper(), line.mid(at + marker.size()).trimmed()});
    }
    return drives;
}

QString windowsPath(const QString &path, const QString &home, const QVector<Drive> &drives)
{
    if (!path.startsWith(QLatin1Char('/')))
        return path;
    // the person's own home first (it may not be under /home), then any home folder
    if (!home.isEmpty() && under(path, home)) {
        const QString inHome = path.mid(home.size());
        if (under(path, home + QLatin1Char('/') + thisPc))
            return thisPc + backslashed(inHome.mid(thisPc.size() + 1));
        return QStringLiteral("C:\\Users\\%1").arg(QDir(home).dirName()) + backslashed(inHome);
    }
    if (path.startsWith(QStringLiteral("/home/")))
        return QStringLiteral("C:\\Users\\") + backslashed(path.mid(6));
    // another drive: the longest mount that holds the path
    const Drive *best = nullptr;
    for (const Drive &d : drives) {
        if (d.mount == QLatin1String("/") || d.mount.isEmpty() || !under(path, d.mount))
            continue;
        if (!best || d.mount.size() > best->mount.size())
            best = &d;
    }
    if (best) {
        const QString rest = path.mid(best->mount.size());
        return QStringLiteral("%1:").arg(best->letter) + (rest.isEmpty() ? QStringLiteral("\\") : backslashed(rest));
    }
    return QStringLiteral("C:") + backslashed(path);
}

QString realPath(const QString &typed, const QString &home, const QVector<Drive> &drives)
{
    // This PC, or something inside it
    if (typed.compare(thisPc, Qt::CaseInsensitive) == 0 || typed.startsWith(thisPc + QLatin1Char('\\'), Qt::CaseInsensitive) || typed.startsWith(thisPc + QLatin1Char('/'), Qt::CaseInsensitive))
        return home + QLatin1Char('/') + thisPc + forwardSlashed(typed.mid(thisPc.size()));
    // a drive letter, a colon, and then a slash or nothing
    if (typed.size() < 2 || !typed[0].isLetter() || typed[0].unicode() > 127 || typed[1] != QLatin1Char(':'))
        return typed;
    if (typed.size() > 2 && typed[2] != QLatin1Char('\\') && typed[2] != QLatin1Char('/'))
        return typed;
    const QChar letter = typed[0].toUpper();
    const QString rest = forwardSlashed(typed.mid(2));
    if (letter == QLatin1Char('C')) {
        const QStringList parts = rest.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (!parts.isEmpty() && parts[0].compare(QLatin1String("Users"), Qt::CaseInsensitive) == 0) {
            if (parts.size() == 1)
                return QStringLiteral("/home");
            QString tail = parts.size() > 2 ? QLatin1Char('/') + parts.mid(2).join(QLatin1Char('/')) : QString();
            if (rest.endsWith(QLatin1Char('/')))
                tail += QLatin1Char('/');
            if (!home.isEmpty() && parts[1].compare(QDir(home).dirName(), Qt::CaseInsensitive) == 0)
                return home + tail;
            return QStringLiteral("/home/") + parts[1] + tail;
        }
        return rest.isEmpty() ? QStringLiteral("/") : rest;
    }
    for (const Drive &d : drives) {
        if (d.letter == letter && !d.mount.isEmpty())
            return d.mount + rest;
    }
    return typed;
}

View::View(const Sources &sources)
    : m_sources(sources)
{
    reload();
}

View &View::instance()
{
    static View view = [] {
        Sources s;
        const QByteArray xdg = qgetenv("XDG_CONFIG_HOME");
        s.userExperience = (xdg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config") : QString::fromLocal8Bit(xdg)) + QStringLiteral("/nisse/experience");
        s.systemExperience = QStringLiteral("/etc/nisse/experience");
        s.home = QDir::homePath();
        const QByteArray program = qgetenv("NISSE_PATHVIEW_DRIVES");
        s.drivesProgram = program.isEmpty() ? QStringLiteral("/usr/bin/nisse-drive-letters") : QString::fromLocal8Bit(program);
        return View(s);
    }();
    return view;
}

void View::reload()
{
    // the person's own file, else the system's answer, else Unix-like; any word but the exact one counts as Unix-like
    QString word = trimmedWord(m_sources.userExperience);
    if (word != QLatin1String("windows-like") && word != QLatin1String("unix-like"))
        word = trimmedWord(m_sources.systemExperience);
    m_active = word == QLatin1String("windows-like");
    m_drives.clear();
    if (!m_active || m_sources.drivesProgram.isEmpty() || !QFileInfo(m_sources.drivesProgram).isExecutable())
        return;
    QProcess p;
    p.start(m_sources.drivesProgram, {QStringLiteral("list")});
    if (!p.waitForFinished(ProgramWaitMs)) {
        p.kill();
        p.waitForFinished(500);
        return;
    }
    if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0)
        m_drives = parseDrives(p.readAllStandardOutput());
}

QString View::toWindows(const QString &path) const
{
    return m_active ? windowsPath(path, m_sources.home, m_drives) : path;
}

QString View::toReal(const QString &typed) const
{
    return m_active ? realPath(typed, m_sources.home, m_drives) : typed;
}
}
}
