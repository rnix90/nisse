// SPDX-License-Identifier: GPL-2.0-or-later
#include "DesktopNotify.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QVariantMap>

namespace {
const QString kService = QStringLiteral("org.freedesktop.Notifications");
const QString kPath = QStringLiteral("/org/freedesktop/Notifications");
}

DesktopNotify::DesktopNotify(QObject *parent)
    : QObject(parent)
    , m_send([](const QDBusMessage &m) { QDBusConnection::sessionBus().send(m); })
{
    QDBusConnection::sessionBus().connect(kService, kPath, kService, QStringLiteral("ActionInvoked"), this,
                                          SLOT(onActionInvoked(uint, QString)));
    QDBusConnection::sessionBus().connect(kService, kPath, kService, QStringLiteral("ActivationToken"), this,
                                          SLOT(onActivationToken(uint, QString)));
}

QString DesktopNotify::soundName()
{
    return QStringLiteral("nisse-needs-you");
}

QDBusMessage DesktopNotify::message(const QString &title, const QString &body, const QStringList &choices, bool urgent)
{
    QDBusMessage message = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("Notify"));
    QVariantMap hints;
    hints.insert(QStringLiteral("desktop-entry"), QStringLiteral("nisse-panel"));
    hints.insert(QStringLiteral("urgency"), QVariant::fromValue(static_cast<uchar>(urgent ? 2 : 1)));
    if (urgent)
        hints.insert(QStringLiteral("sound-name"), soundName()); // freedesktop notification spec: a themed sound name
    message << QStringLiteral("nisse") << uint(0) << QStringLiteral("nisse-panel") << title << body
            << (QStringList{QStringLiteral("default"), QStringLiteral("Open")} + choices) << hints << int(-1);
    return message;
}

QDBusMessage DesktopNotify::closeMessage(uint id)
{
    QDBusMessage message = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("CloseNotification"));
    message << id;
    return message;
}

int DesktopNotify::show(const QString &title, const QString &body, const QStringList &choices, bool urgent)
{
    const int key = ++m_next;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message(title, body, choices, urgent)), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, key](QDBusPendingCallWatcher *w) {
        const QDBusPendingReply<uint> reply = *w;
        if (reply.isValid()) {
            shown(key, reply.value());
        } else {
            m_closeWhenKnown.remove(key); // an error (no notification service) just means no notice, so nothing to close
        }
        w->deleteLater();
    });
    return key;
}

void DesktopNotify::shown(int key, uint id)
{
    m_ours.insert(id);
    m_keys.insert(id, key);
    if (m_closeWhenKnown.remove(key)) {
        m_closed.insert(key);
        m_send(closeMessage(id));
        return;
    }
    m_ids.insert(key, id);
}

void DesktopNotify::close(int key)
{
    if (m_closed.contains(key))
        return;
    if (m_ids.contains(key)) {
        m_closed.insert(key);
        m_send(closeMessage(m_ids.take(key)));
        return;
    }
    m_closeWhenKnown.insert(key);
}

void DesktopNotify::onActionInvoked(uint id, const QString &action)
{
    if (!m_ours.contains(id))
        return;
    if (action == QLatin1String("default"))
        emit activated();
    else
        emit actionChosen(m_keys.value(id), action);
}

void DesktopNotify::onActivationToken(uint id, const QString &token)
{
    if (m_ours.contains(id))
        emit activationTokenProvided(token);
}
