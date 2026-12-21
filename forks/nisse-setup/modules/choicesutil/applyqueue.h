// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

// N-901j: the queue behind ChoicesUtil::applyChoice. The page stays usable while an answer is applied (it may install software and take
// minutes); the root helper applies each answer at once, so answers go to it one at a time. An answer to a choice that is still waiting
// replaces the waiting one; an answer to the choice that is running waits for it as its own job. Plain Qt Core, no KAuth, so it is testable.

#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <optional>

class ApplyQueue
{
public:
    struct Job {
        QString id;
        QVariant value;
    };

    /** Adds an answer, or replaces the waiting answer for the same choice. */
    void enqueue(const QString &id, const QVariant &value);

    /** The next job if nothing is running (it is then running until finish()), otherwise nothing. */
    std::optional<Job> start();

    /** The running job is done (it worked or it did not). */
    void finish();

    /** True while a job runs or waits. */
    bool busy() const;

    /** True if the choice has a running or waiting answer. */
    bool isPending(const QString &id) const;

    /** The choices with a running or waiting answer, the running one first, then in the order they were given. */
    QStringList pendingIds() const;

private:
    QList<Job> m_waiting;
    std::optional<Job> m_running;
};
