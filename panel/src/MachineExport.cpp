// SPDX-License-Identifier: GPL-2.0-or-later
#include "MachineExport.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

MachineExport::MachineExport(const QString &program, QObject *parent)
    : QObject(parent)
    , m_program(program)
{
}

QString MachineExport::suggestedFolder(const QString &mediaRoot, const QString &fallback)
{
    const QStringList sticks = QDir(mediaRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    return sticks.isEmpty() ? fallback : QDir(mediaRoot).filePath(sticks.first());
}

namespace {
// nisse-machine's one line of JSON, in words: what was exported, and what was not and why.
QString summaryOf(const QByteArray &out, bool *ok)
{
    const QJsonObject o = QJsonDocument::fromJson(out.trimmed().split('\n').last()).object();
    if (o.contains(QStringLiteral("error"))) {
        *ok = false;
        return o.value(QStringLiteral("error")).toString();
    }
    QStringList parts;
    for (const QJsonValue &p : o.value(QStringLiteral("parts")).toArray())
        parts << p.toString();
    QStringList skipped;
    const QJsonObject s = o.value(QStringLiteral("skipped")).toObject();
    for (auto it = s.begin(); it != s.end(); ++it)
        skipped << QStringLiteral("%1 (%2)").arg(it.key(), it.value().toString());
    QString words = QStringLiteral("Exported: %1.").arg(parts.isEmpty() ? QStringLiteral("nothing") : parts.join(QStringLiteral(", ")));
    if (!skipped.isEmpty())
        words += QStringLiteral(" Not exported: %1.").arg(skipped.join(QStringLiteral(", ")));
    return words;
}
}

QString MachineExport::start(const QString &file, const QString &passphrase, const QString &again)
{
    if (file.trimmed().isEmpty())
        return QStringLiteral("Choose where to save the file.");
    if (passphrase != again)
        return QStringLiteral("The two passphrases are not the same.");
    if (passphrase.size() < 8)
        return QStringLiteral("Use a passphrase of at least 8 characters.");
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        bool ok = status == QProcess::NormalExit && code == 0;
        const QByteArray out = process->readAllStandardOutput();
        QString summary = summaryOf(out, &ok);
        if (summary.isEmpty())
            summary = QStringLiteral("The export did not finish.");
        process->deleteLater();
        emit finished(ok, summary);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        emit finished(false, QStringLiteral("The export helper could not be started."));
    });
    process->start(m_program, {QStringLiteral("export"), QStringLiteral("--out"), file});
    process->write(passphrase.toUtf8());
    process->closeWriteChannel();
    return QString();
}
