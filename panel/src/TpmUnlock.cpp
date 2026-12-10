// SPDX-License-Identifier: GPL-2.0-or-later
#include "TpmUnlock.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

TpmUnlock::TpmUnlock(const QStringList &asRoot, const QString &statusProgram, QObject *parent)
    : QObject(parent)
    , m_asRoot(asRoot)
    , m_status(statusProgram)
{
    refresh();
}

void TpmUnlock::refresh()
{
    QProcess p;
    p.start(m_status, {QStringLiteral("status")});
    if (p.waitForFinished(10000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) {
        const QJsonObject s = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
        m_available = s.value(QStringLiteral("available")).toBool();
        m_on = s.value(QStringLiteral("on")).toBool();
        m_why = s.value(QStringLiteral("why")).toString();
    } else {
        m_available = false;
        m_on = false;
        m_why.clear();
    }
    emit changed();
}

QString TpmUnlock::turnOn(const QString &passphrase, const QString &bootPassword, const QString &again)
{
    if (passphrase.isEmpty())
        return QStringLiteral("Type the disk passphrase.");
    if (bootPassword.size() < 8)
        return QStringLiteral("Choose a boot menu password of at least 8 characters.");
    if (bootPassword != again)
        return QStringLiteral("The two boot menu passwords are not the same.");
    if (passphrase.contains(QLatin1Char('\n')) || bootPassword.contains(QLatin1Char('\n')))
        return QStringLiteral("A password is one line.");
    run(QStringLiteral("enable"), passphrase.toUtf8() + '\n' + bootPassword.toUtf8() + '\n');
    return QString();
}

void TpmUnlock::turnOff()
{
    run(QStringLiteral("disable"), QByteArray());
}

void TpmUnlock::run(const QString &verb, const QByteArray &input)
{
    if (m_busy || m_asRoot.isEmpty())
        return;
    m_busy = true;
    emit changed();
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        const bool ok = status == QProcess::NormalExit && code == 0;
        QString message = QString::fromUtf8(process->readAllStandardOutput().trimmed().split('\n').last()).trimmed();
        if (message.isEmpty())
            message = ok ? QString() : QStringLiteral("Nothing was changed.");
        process->deleteLater();
        m_busy = false;
        refresh();
        emit finished(ok, message);
    });
    // a helper that cannot start sends no finished signal: without this the switch would stay busy (review finding 14)
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        m_busy = false;
        refresh();
        emit finished(false, QStringLiteral("The chip unlock helper could not be started."));
    });
    process->start(m_asRoot.first(), m_asRoot.mid(1) << verb);
    process->write(input);
    process->closeWriteChannel();
}
