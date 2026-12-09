// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#include "machineimport.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStringList>

namespace NisseImport
{

QString personAccount(const QString &passwd)
{
    QString best;
    int bestUid = -1;
    for (const QString &line : passwd.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList f = line.split(QLatin1Char(':'));
        if (f.size() < 7)
            continue;
        bool ok = false;
        const int uid = f.at(2).toInt(&ok);
        const QString shell = f.at(6).trimmed();
        if (!ok || uid < 1000 || uid >= 60000 || shell.endsWith(QLatin1String("nologin")) || shell.endsWith(QLatin1String("false")))
            continue;
        if (bestUid < 0 || uid < bestUid) {
            bestUid = uid;
            best = f.at(0);
        }
    }
    return best;
}

QString summary(const QByteArray &finishJson)
{
    const QJsonObject o = QJsonDocument::fromJson(finishJson.trimmed().split('\n').last()).object();
    QStringList done;
    QStringList notDone;
    const QJsonObject apps = o.value(QStringLiteral("apps")).toObject();
    const int installed = apps.value(QStringLiteral("installed")).toArray().size();
    if (installed > 0)
        done << (installed == 1 ? QStringLiteral("1 app") : QStringLiteral("%1 apps").arg(installed));
    for (const QJsonValue &m : apps.value(QStringLiteral("missing")).toArray())
        notDone << m.toString();
    if (o.value(QStringLiteral("home")).toString() == QLatin1String("done"))
        done << QStringLiteral("your keys and settings");
    else if (o.contains(QStringLiteral("home")))
        notDone << QStringLiteral("keys and settings: %1").arg(o.value(QStringLiteral("home")).toString());
    if (o.contains(QStringLiteral("gpg")) && o.value(QStringLiteral("gpg")).toString() != QLatin1String("done"))
        notDone << QStringLiteral("GPG keys: %1").arg(o.value(QStringLiteral("gpg")).toString());
    QString words = done.isEmpty() ? QStringLiteral("Nothing was imported yet.") : QStringLiteral("Imported %1.").arg(done.join(QStringLiteral(", ")));
    const QString wallet = o.value(QStringLiteral("wallet")).toString();
    if (wallet.startsWith(QLatin1String("sealed")))
        words += QStringLiteral(" Your passwords go into your wallet when you first log in.");
    else if (!wallet.isEmpty())
        notDone << QStringLiteral("passwords: %1").arg(wallet);
    if (!notDone.isEmpty())
        words += QStringLiteral(" Not imported: %1.").arg(notDone.join(QStringLiteral("; ")));
    return words;
}

namespace
{
// Runs nisse-machine with `args` (and `input` on stdin); its one line of JSON, or an error in words.
bool call(const QString &program, const QStringList &args, const QByteArray &input, QByteArray *out, QString *why)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForStarted(10000)) {
        *why = QStringLiteral("The import helper could not be started.");
        return false;
    }
    p.write(input);
    p.closeWriteChannel();
    // installing the apps takes minutes
    p.waitForFinished(3600 * 1000);
    *out = p.readAllStandardOutput();
    if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0)
        return true;
    const QJsonObject o = QJsonDocument::fromJson(out->trimmed().split('\n').last()).object();
    *why = o.value(QStringLiteral("error")).toString();
    if (why->isEmpty())
        *why = QStringLiteral("The import did not finish.");
    return false;
}
}

Result run(const QString &file, const QString &passphrase, const QString &program, const QString &passwd)
{
    Result r;
    if (file.trimmed().isEmpty()) {
        r.message = QStringLiteral("Choose the file to import.");
        return r;
    }
    const QString person = personAccount(passwd);
    if (person.isEmpty()) {
        r.message = QStringLiteral("There is no account to import into.");
        return r;
    }
    QByteArray out;
    if (!call(program, {QStringLiteral("stage"), QStringLiteral("--file"), file}, passphrase.toUtf8(), &out, &r.message))
        return r;
    if (!call(program, {QStringLiteral("finish"), QStringLiteral("--user"), person}, QByteArray(), &out, &r.message))
        return r;
    r.ok = true;
    r.summary = summary(out);
    return r;
}

}
