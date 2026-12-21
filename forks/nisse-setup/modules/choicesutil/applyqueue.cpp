// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#include "applyqueue.h"

void ApplyQueue::enqueue(const QString &id, const QVariant &value)
{
    for (Job &job : m_waiting) {
        if (job.id == id) {
            job.value = value;
            return;
        }
    }
    m_waiting.append({id, value});
}

std::optional<ApplyQueue::Job> ApplyQueue::start()
{
    if (m_running || m_waiting.isEmpty()) {
        return std::nullopt;
    }
    m_running = m_waiting.takeFirst();
    return m_running;
}

void ApplyQueue::finish()
{
    m_running.reset();
}

bool ApplyQueue::busy() const
{
    return m_running.has_value() || !m_waiting.isEmpty();
}

bool ApplyQueue::isPending(const QString &id) const
{
    return pendingIds().contains(id);
}

QStringList ApplyQueue::pendingIds() const
{
    QStringList ids;
    if (m_running) {
        ids << m_running->id;
    }
    for (const Job &job : m_waiting) {
        if (!ids.contains(job.id)) {
            ids << job.id;
        }
    }
    return ids;
}
