// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tpmutil.h"

#include <KAuth/Action>
#include <KAuth/ExecuteJob>

#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QWindow>

using namespace Qt::StringLiterals;

TpmUtil::TpmUtil(QObject *parent)
    : QObject(parent)
{
    // nisse-tpm-unlock status needs no root: the volume's LUKS2 type and the chip's version are readable by anyone
    QProcess p;
    p.start(u"/usr/libexec/nisse/nisse-tpm-unlock"_s, {u"status"_s});
    if (p.waitForFinished(10000) && p.exitCode() == 0) {
        const QJsonObject s = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
        m_offered = s.value(u"available"_s).toBool() && !s.value(u"on"_s).toBool();
    }
}

void TpmUtil::start(const QString &passphrase, const QString &bootPassword)
{
    if (m_busy)
        return;
    m_busy = true;
    m_error.clear();
    m_message.clear();
    Q_EMIT changed();

    QList<QWindow *> windows = QGuiApplication::topLevelWindows();
    KAuth::Action action(u"org.nisse.setup.tpmunlock"_s);
    action.setParentWindow(windows.isEmpty() ? nullptr : windows.first());
    action.setHelperId(u"org.nisse.setup"_s);
    action.setArguments({{u"passphrase"_s, passphrase}, {u"bootpassword"_s, bootPassword}});
    // the boot images are rebuilt
    action.setTimeout(600 * 1000);
    KAuth::ExecuteJob *job = action.execute();
    connect(job, &KAuth::ExecuteJob::result, this, [this, job]() {
        if (job->error() == 0) {
            m_message = job->data().value(u"message"_s).toString();
        } else {
            m_error = job->errorString().isEmpty() ? u"The chip unlock did not finish."_s : job->errorString();
        }
        m_busy = false;
        Q_EMIT changed();
    });
    job->start();
}
