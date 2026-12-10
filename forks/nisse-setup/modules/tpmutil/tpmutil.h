// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <qqmlintegration.h>

/**
 * Unlock with This Computer's Chip (N-518d; Bert, 2026-12-09: a setup page of its own and a Settings section): whether this
 * computer can (`nisse-tpm-unlock status`: the root disk on LUKS2 and a TPM 2.0 chip), and turning it on through the root
 * helper (the KAuth action `org.nisse.setup.tpmunlock`) with the disk passphrase, which is never stored.
 */
class TpmUtil : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /** The root disk is LUKS2 and the computer has a TPM 2.0 chip, and the chip does not unlock it yet. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    /** True while the helper runs (the boot images are rebuilt). */
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    /** Why it failed, one plain line; empty when it did not or has not. */
    Q_PROPERTY(QString error READ error NOTIFY changed)
    /** What was done, once it is. */
    Q_PROPERTY(QString message READ message NOTIFY changed)

public:
    explicit TpmUtil(QObject *parent = nullptr);

    bool offered() const { return m_offered; }
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }
    QString message() const { return m_message; }

    /** Turns the chip unlock on with the disk `passphrase` and the `bootPassword` that locks GRUB's editor, in the background. */
    Q_INVOKABLE void start(const QString &passphrase, const QString &bootPassword);

Q_SIGNALS:
    void changed();

private:
    bool m_offered = false;
    bool m_busy = false;
    QString m_error;
    QString m_message;
};
