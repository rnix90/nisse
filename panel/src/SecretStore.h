// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QString>

// Saves one of nisse's secrets in the person's wallet (N-706): the value goes to `nisse-secrets store NAME` on its standard
// input, never on a command line and never through the daemon. Listing and removing go through the daemon (audited).
class SecretStore : public QObject
{
    Q_OBJECT

public:
    explicit SecretStore(const QString &program = QStringLiteral("/usr/bin/nisse-secrets"), QObject *parent = nullptr);

    // Saves `value` under `name`. Returns what went wrong in words, or an empty string when it was saved.
    Q_INVOKABLE QString store(const QString &name, const QString &value);

signals:
    void stored(const QString &name);

private:
    QString m_program;
};
