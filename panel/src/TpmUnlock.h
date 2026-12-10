// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <QObject>
#include <QString>
#include <QStringList>

// Settings' Unlock with This Computer's Chip (N-518d; Bert, 2026-12-09: a setup page of its own and a Settings section). The
// state comes from `nisse-tpm-unlock status`, which needs no root; turning it on or off runs the helper as root through
// pkexec (the polkit action org.nisse.tpm-unlock asks for an administrator's password every time), the disk passphrase on
// its standard input, never stored and never on a command line.
class TpmUnlock : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool on READ on NOTIFY changed)
    Q_PROPERTY(QString why READ why NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    explicit TpmUnlock(const QStringList &asRoot = {QStringLiteral("pkexec"), QStringLiteral("/usr/libexec/nisse/nisse-tpm-unlock")},
                       const QString &statusProgram = QStringLiteral("/usr/libexec/nisse/nisse-tpm-unlock"), QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool on() const { return m_on; }
    QString why() const { return m_why; }
    bool busy() const { return m_busy; }

    // Reads the state again.
    Q_INVOKABLE void refresh();
    // Turns it on with the disk `passphrase` and a boot menu password (typed twice) that locks GRUB's editor; a refusal before anything runs comes back at once, else "" and finished later.
    Q_INVOKABLE QString turnOn(const QString &passphrase, const QString &bootPassword, const QString &again);
    // Turns it off.
    Q_INVOKABLE void turnOff();

signals:
    void changed();
    void finished(bool ok, const QString &message);

private:
    void run(const QString &verb, const QByteArray &input);
    // reads the status in the background, then calls `then`
    void refreshThen(std::function<void()> then);

    QStringList m_asRoot;
    QString m_status;
    bool m_available = false;
    bool m_on = false;
    QString m_why;
    bool m_busy = false;
};
