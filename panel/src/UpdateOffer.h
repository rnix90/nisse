// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QStringList>
#include <functional>

// When the panel offers "Updates Are Ready" (N-704, per N-703: security updates go in by themselves, the rest waits for the
// person). Due when updates other than the security ones wait (nisse-auto-update check counts them into `available`),
// nothing is running or waiting to be verified (safe-apply's `state`), and it was not offered in the last day (`memory`,
// in the person's own state folder). Install runs safe-apply through polkit, asked every time.
class UpdateOffer
{
public:
    UpdateOffer(const QString &available = QStringLiteral("/var/lib/nisse/update/available"),
                const QString &state = QStringLiteral("/var/lib/nisse/update/state"), const QString &memory = QString());

    // The clock in unix seconds (tests set one).
    void setClock(std::function<qint64()> clock) { m_clock = std::move(clock); }

    bool due() const;
    // How many updates other than the security ones wait.
    int waiting() const;
    // Remembers that it was offered now (Install or Later alike: Later asks again the next day).
    void offered();
    // What Install runs.
    static QStringList installCommand();

private:
    qint64 now() const;

    QString m_available;
    QString m_state;
    QString m_memory;
    std::function<qint64()> m_clock;
};
