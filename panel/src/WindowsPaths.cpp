// SPDX-License-Identifier: GPL-2.0-or-later
#include "WindowsPaths.h"

#include <QDir>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <algorithm>
#include <functional>

static constexpr int ASK_MS = 5000;

WindowsPaths::WindowsPaths(const QString &experience, const QString &drives, const QString &home, QObject *parent)
    : QObject(parent), m_experience(experience), m_drives(drives), m_home(home.isEmpty() ? QDir::homePath() : home)
{
}

void WindowsPaths::run(const QString &program, const QStringList &arguments, std::function<void(const QByteArray &, bool)> done)
{
    auto *process = new QProcess(this);
    auto *patience = new QTimer(process);
    patience->setSingleShot(true);
    connect(patience, &QTimer::timeout, process, &QProcess::kill);
    connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
        const bool ran = status == QProcess::NormalExit && code == 0;
        done(ran ? process->readAllStandardOutput() : QByteArray(), ran);
        process->deleteLater();
    });
    connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            done({}, false);
            process->deleteLater();
        }
    });
    patience->start(ASK_MS);
    process->start(program, arguments);
}

void WindowsPaths::refresh()
{
    run(m_experience, {QStringLiteral("status")}, [this](const QByteArray &out, bool ran) {
        const bool windows = ran && out.trimmed() == "windows-like";
        auto finish = [this, windows](const QVector<Drive> &drives) {
            const bool changed = !m_ready || m_active != windows || m_driveList.size() != drives.size();
            m_ready = true;
            m_active = windows;
            m_driveList = drives;
            if (changed)
                emit this->changed();
        };
        if (!windows) {
            finish({});
            return;
        }
        run(m_drives, {QStringLiteral("list")}, [finish](const QByteArray &list, bool listed) { finish(listed ? parseDrives(list) : QVector<Drive>()); });
    });
}

QString WindowsPaths::annotate(const QString &text) const
{
    return m_active ? translate(text, m_home, m_driveList) : text;
}

QVector<WindowsPaths::Drive> WindowsPaths::parseDrives(const QByteArray &output)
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

static QString backslashed(const QString &rest)
{
    QString out = rest;
    out.replace(QLatin1Char('/'), QLatin1Char('\\'));
    return out;
}

QString WindowsPaths::windowsPath(const QString &path, const QString &home, const QVector<Drive> &drives)
{
    auto under = [&path](const QString &base) { return path == base || path.startsWith(base + QLatin1Char('/')); };
    // the person's own home first (it may not be under /home), then any home folder
    if (!home.isEmpty() && under(home))
        return QStringLiteral("C:\\Users\\%1").arg(QDir(home).dirName()) + backslashed(path.mid(home.size()));
    if (path.startsWith(QStringLiteral("/home/"))) {
        const QString rest = path.mid(6);
        return QStringLiteral("C:\\Users\\") + backslashed(rest);
    }
    // another drive: the longest mount that holds the path
    const Drive *best = nullptr;
    for (const Drive &d : drives) {
        if (d.mount == QLatin1String("/") || d.mount.isEmpty() || !under(d.mount))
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

static const QRegularExpression &pathPattern()
{
    // an absolute path that starts a word: not after a letter, digit, slash, colon, dot, tilde, backslash or dash (so never inside a URL, "and/or" or "3/4")
    static const QRegularExpression re(QStringLiteral(R"((?<![\w/:.~\\-])(/[\w.@+%~-]+(?:/[\w.@+%~-]*)*))"));
    return re;
}

static bool knownRoot(const QString &path)
{
    static const QSet<QString> roots = {QStringLiteral("home"), QStringLiteral("mnt"), QStringLiteral("media"), QStringLiteral("run"), QStringLiteral("etc"),
                                        QStringLiteral("usr"), QStringLiteral("var"), QStringLiteral("opt"), QStringLiteral("tmp"), QStringLiteral("srv"),
                                        QStringLiteral("boot"), QStringLiteral("root"), QStringLiteral("bin"), QStringLiteral("sbin"), QStringLiteral("lib"),
                                        QStringLiteral("lib64"), QStringLiteral("dev"), QStringLiteral("proc"), QStringLiteral("sys")};
    return roots.contains(path.section(QLatin1Char('/'), 1, 1));
}

// one stretch of prose
static QString prose(const QString &text, const QString &home, const QVector<WindowsPaths::Drive> &drives, QSet<QString> &given)
{
    QString out;
    int last = 0;
    auto it = pathPattern().globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        QString path = m.captured(1);
        int end = m.capturedEnd(1);
        // a full stop at the end of a sentence is not part of the path
        while (path.endsWith(QLatin1Char('.'))) {
            path.chop(1);
            --end;
        }
        const int start = m.capturedStart(1);
        if (path.size() < 2 || !knownRoot(path))
            continue;
        out += text.mid(last, start - last);
        last = end;
        const bool alreadySaidBoth = text.left(start).endsWith(QStringLiteral("which is "), Qt::CaseInsensitive);
        if (alreadySaidBoth) {
            given.insert(path);
            out += path;
            continue;
        }
        const QString windows = WindowsPaths::windowsPath(path, home, drives);
        if (given.contains(path)) {
            out += windows;
        } else {
            given.insert(path);
            out += windows + QStringLiteral(", which is ") + path;
        }
    }
    out += text.mid(last);
    return out;
}

QString WindowsPaths::translate(const QString &text, const QString &home, const QVector<Drive> &drives)
{
    QString out;
    QSet<QString> given;
    int i = 0;
    while (i < text.size()) {
        if (text.mid(i, 3) == QLatin1String("```")) {
            const int close = text.indexOf(QStringLiteral("```"), i + 3);
            const int stop = close < 0 ? text.size() : close + 3;
            out += text.mid(i, stop - i);
            i = stop;
        } else if (text[i] == QLatin1Char('`')) {
            const int close = text.indexOf(QLatin1Char('`'), i + 1);
            const int stop = close < 0 ? text.size() : close + 1;
            out += text.mid(i, stop - i);
            i = stop;
        } else {
            int next = text.indexOf(QLatin1Char('`'), i);
            if (next < 0)
                next = text.size();
            out += prose(text.mid(i, next - i), home, drives, given);
            i = next;
        }
    }
    return out;
}
