// SPDX-License-Identifier: GPL-2.0-or-later
#include "SecretStore.h"

#include <QProcess>

SecretStore::SecretStore(const QString &program, QObject *parent)
    : QObject(parent)
    , m_program(program)
{
}

QString SecretStore::store(const QString &name, const QString &value)
{
    if (name.isEmpty())
        return QStringLiteral("Give the secret a name.");
    if (value.isEmpty())
        return QStringLiteral("Type the secret first.");
    QProcess process;
    process.start(m_program, {QStringLiteral("store"), name});
    if (!process.waitForStarted(5000))
        return QStringLiteral("The secrets helper could not be started.");
    process.write(value.toUtf8());
    process.closeWriteChannel();
    if (!process.waitForFinished(20000)) {
        process.kill();
        return QStringLiteral("The wallet did not answer.");
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString said = QString::fromUtf8(process.readAllStandardError()).trimmed();
        if (said.startsWith(QLatin1String("nisse-secrets: ")))
            said = said.mid(15);
        return said.isEmpty() ? QStringLiteral("The wallet did not take the secret.") : said;
    }
    emit stored(name);
    return QString();
}
