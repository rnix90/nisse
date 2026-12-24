// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

// A quiet look, every couple of minutes, at the private network the person picked at setup (N-928): `nisse-private-network status` is asked and only its
// state is read. Signed out, stopped and not installed are "down"; everything else, including an answer that cannot be read, says nothing. It changes nothing
// and never pops up: the tray tooltip says so and the AI can say more when asked (the private_network_status tool).
class PrivateNetworkWatch : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool down READ down NOTIFY changed)

public:
    explicit PrivateNetworkWatch(const QString &program = QStringLiteral("nisse-private-network"), QObject *parent = nullptr);

    bool down() const { return m_down; }
    // Asks now, and then every two minutes.
    void start();
    Q_INVOKABLE void check();

signals:
    void changed();

private:
    QString m_program;
    bool m_down = false;
    QProcess *m_proc = nullptr;
    QTimer m_timer;
};
