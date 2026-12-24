// SPDX-License-Identifier: GPL-2.0-or-later
#include "PrivateNetworkWatch.h"

#include <QJsonDocument>
#include <QJsonObject>

PrivateNetworkWatch::PrivateNetworkWatch(const QString &program, QObject *parent)
    : QObject(parent)
    , m_program(program)
{
    connect(&m_timer, &QTimer::timeout, this, &PrivateNetworkWatch::check);
}

void PrivateNetworkWatch::start()
{
    check();
    m_timer.start(2 * 60 * 1000);
}

void PrivateNetworkWatch::check()
{
    if (m_proc) {
        return; // the last look has not come back
    }
    m_proc = new QProcess(this);
    auto settle = [this](bool down) {
        m_proc->deleteLater();
        m_proc = nullptr;
        if (down != m_down) {
            m_down = down;
            emit changed();
        }
    };
    connect(m_proc, &QProcess::finished, this, [this, settle](int code, QProcess::ExitStatus status) {
        bool down = false;
        if (status == QProcess::NormalExit && code == 0) {
            const QString state = QJsonDocument::fromJson(m_proc->readAllStandardOutput()).object().value(QStringLiteral("state")).toString();
            down = state == QLatin1String("signed-out") || state == QLatin1String("stopped") || state == QLatin1String("not-installed");
        }
        settle(down);
    });
    connect(m_proc, &QProcess::errorOccurred, this, [this, settle](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            settle(false);
        }
    });
    m_proc->start(m_program, {QStringLiteral("status")});
}
