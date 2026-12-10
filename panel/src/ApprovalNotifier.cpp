// SPDX-License-Identifier: GPL-2.0-or-later
#include "ApprovalNotifier.h"

#include <QPointer>

namespace {
const QString kTitle = QStringLiteral("nisse needs you");
constexpr int kRecheckMs = 10000;
constexpr int kSeenLimit = 500;
}

ApprovalNotifier::ApprovalNotifier(Hooks hooks, QObject *parent)
    : QObject(parent)
    , m_hooks(std::move(hooks))
{
    m_timer.setInterval(kRecheckMs);
    connect(&m_timer, &QTimer::timeout, this, &ApprovalNotifier::recheck);
}

QString ApprovalNotifier::shorten(const QString &text, int limit)
{
    const QString one = text.simplified();
    return one.size() <= limit ? one : one.left(limit - 3) + QStringLiteral("...");
}

void ApprovalNotifier::pending(const QString &id, const QString &summary)
{
    if (m_seen.contains(id))
        return;
    if (m_seen.size() >= kSeenLimit)
        m_seen.clear();
    m_seen.insert(id);
    if (m_hooks.windowActive())
        return;
    m_checking.insert(id, summary);
    QPointer<ApprovalNotifier> self(this);
    m_hooks.micInUse([self, id](bool busy) {
        if (!self || !self->m_checking.contains(id))
            return; // gone, or decided while the microphone was checked
        const QString summary = self->m_checking.take(id);
        if (busy) {
            self->m_held.insert(id, summary);
            self->m_timer.start();
            return;
        }
        if (!self->m_hooks.windowActive())
            self->announce(shorten(summary), {id});
    });
}

void ApprovalNotifier::announce(const QString &body, const QStringList &ids)
{
    const int key = m_hooks.notify(kTitle, body);
    for (const QString &id : ids)
        m_noticeOf.insert(id, key);
    m_stillWaiting.insert(key, ids.size());
}

void ApprovalNotifier::resolved(const QString &id)
{
    m_checking.remove(id);
    m_held.remove(id);
    if (m_held.isEmpty())
        m_timer.stop();
    // the notice that announced it closes once none of its approvals waits any more (N-205a)
    if (!m_noticeOf.contains(id))
        return;
    const int key = m_noticeOf.take(id);
    if (--m_stillWaiting[key] <= 0) {
        m_stillWaiting.remove(key);
        if (m_hooks.close)
            m_hooks.close(key);
    }
}

void ApprovalNotifier::recheck()
{
    if (m_held.isEmpty()) {
        m_timer.stop();
        return;
    }
    if (m_hooks.windowActive()) {
        m_held.clear();
        m_timer.stop();
        return;
    }
    if (m_rechecking)
        return;
    m_rechecking = true;
    QPointer<ApprovalNotifier> self(this);
    m_hooks.micInUse([self](bool busy) {
        if (!self)
            return;
        self->m_rechecking = false;
        // what is held is read now: approvals may have been decided, or the panel opened, while the microphone was checked
        if (busy || self->m_held.isEmpty())
            return;
        if (self->m_hooks.windowActive()) {
            self->m_held.clear();
            self->m_timer.stop();
            return;
        }
        const QString body = self->m_held.size() == 1 ? shorten(self->m_held.first())
                                                      : QStringLiteral("%1 approvals are waiting.").arg(self->m_held.size());
        const QStringList ids = self->m_held.keys();
        self->m_held.clear();
        self->m_timer.stop();
        self->announce(body, ids);
    });
}
