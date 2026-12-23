// SPDX-License-Identifier: GPL-2.0-or-later
#include "DBusChangeSource.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace
{
const QString kService = QStringLiteral("org.nisse.Daemon1");
const QString kPath = QStringLiteral("/org/nisse/Daemon1");

QDBusMessage call(const QString &method)
{
    return QDBusMessage::createMethodCall(kService, kPath, kService, method);
}

void callBool(QObject *owner, const QDBusMessage &m, std::function<void(bool)> done)
{
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 10000), owner);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, owner, [watcher, done] {
        QDBusPendingReply<bool> reply = *watcher;
        done(!reply.isError() && reply.value());
        watcher->deleteLater();
    });
}
}

DBusChangeSource::DBusChangeSource(QObject *parent)
    : ChangeSource(parent)
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kService, kPath, kService, QStringLiteral("ChangeReady"), this, SLOT(onReady(QString, int)));
    bus.connect(kService, kPath, kService, QStringLiteral("ChangeReverted"), this, SLOT(onReverted(QString, QString)));
}

void DBusChangeSource::begin(const QString &section, const QString &text, std::function<void(const QString &)> done)
{
    QDBusMessage m = call(QStringLiteral("ChangeSection"));
    m << section << text;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 10000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, done] {
        QDBusPendingReply<QString> reply = *watcher;
        done(reply.isError() ? QString() : reply.value());
        watcher->deleteLater();
    });
}

void DBusChangeSource::answer(bool keep, std::function<void(bool)> done)
{
    QDBusMessage m = call(QStringLiteral("KeepChange"));
    m << keep;
    callBool(this, m, done);
}

void DBusChangeSource::loadFailed(std::function<void(bool)> done)
{
    callBool(this, call(QStringLiteral("ChangeLoadFailed")), done);
}
