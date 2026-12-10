// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#include "machineimport.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStringList>

namespace NisseImport
{

QString summary(const QByteArray &stageJson)
{
    const QJsonObject o = QJsonDocument::fromJson(stageJson.trimmed().split('\n').last()).object();
    const QString choices = o.value(QStringLiteral("choices")).toString();
    const QString rest = QStringLiteral("The apps, keys, settings and passwords come in after you first log in.");
    if (choices.startsWith(QLatin1String("not applied")))
        return QStringLiteral("The choices could not be filled in (%1). %2").arg(choices, rest);
    if (choices.startsWith(QLatin1String("imported")))
        return QStringLiteral("Your choices are filled in. %1").arg(rest);
    return rest;
}

Result run(const QString &file, const QString &passphrase, const QString &program, int timeoutMs)
{
    Result r;
    if (file.trimmed().isEmpty()) {
        r.message = QStringLiteral("Choose the file to import.");
        return r;
    }
    QProcess p;
    p.start(program, {QStringLiteral("stage"), QStringLiteral("--file"), file});
    if (!p.waitForStarted(10000)) {
        r.message = QStringLiteral("The import helper could not be started.");
        return r;
    }
    p.write(passphrase.toUtf8());
    p.closeWriteChannel();
    // decrypting a large file takes a while; no apps are installed here. Waited for to the end: a stage cut off half way
    // could keep the file without its sealed passphrase (review of Milestone 2, finding 9)
    if (!p.waitForFinished(timeoutMs)) {
        r.message = QStringLiteral("The import did not finish in time.");
        return r;
    }
    const QByteArray out = p.readAllStandardOutput();
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        r.message = QJsonDocument::fromJson(out.trimmed().split('\n').last()).object().value(QStringLiteral("error")).toString();
        if (r.message.isEmpty())
            r.message = QStringLiteral("The import did not finish.");
        return r;
    }
    r.ok = true;
    r.summary = summary(out);
    return r;
}

}
