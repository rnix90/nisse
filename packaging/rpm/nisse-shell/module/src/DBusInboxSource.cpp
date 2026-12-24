// SPDX-License-Identifier: GPL-2.0-or-later
#include "DBusInboxSource.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QJsonArray>
#include <QJsonDocument>

namespace
{
const QString kService = QStringLiteral("org.nisse.Daemon1");
const QString kPath = QStringLiteral("/org/nisse/Daemon1");

QDBusMessage call(const QString &method)
{
    return QDBusMessage::createMethodCall(kService, kPath, kService, method);
}

template<typename F>
void run(QObject *owner, const QDBusMessage &message, F then)
{
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 5000), owner);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, owner, [watcher, then] {
        QDBusPendingReply<QString> reply = *watcher;
        then(reply.isError() ? QString() : reply.value());
        watcher->deleteLater();
    });
}
}

DBusInboxSource::DBusInboxSource(QObject *parent)
    : InboxSource(parent)
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kService, kPath, kService, QStringLiteral("ItemsChanged"), this, SIGNAL(changed()));
    // a phone changed the watch list or the widgets, or the title bar did (N-940d)
    bus.connect(kService, kPath, kService, QStringLiteral("SharedSetupChanged"), this, SIGNAL(changed()));
    // a daemon that starts after the shell: ask again when it appears
    auto *watcher = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &InboxSource::changed);
}

void DBusInboxSource::list(const QStringList &states, std::function<void(const QString &)> done)
{
    QDBusMessage m = call(QStringLiteral("ListItems"));
    m << QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(states)).toJson(QJsonDocument::Compact));
    run(this, m, [done](const QString &json) { done(json); });
}

void DBusInboxSource::setState(const QString &id, const QString &state, std::function<void(bool)> done)
{
    QDBusMessage m = call(QStringLiteral("SetItemState"));
    m << id << state;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, done] {
        QDBusPendingReply<bool> reply = *watcher;
        done(!reply.isError() && reply.value());
        watcher->deleteLater();
    });
}

void DBusInboxSource::undoLast(std::function<void(const QString &)> done)
{
    run(this, call(QStringLiteral("UndoLastItemChange")), [done](const QString &id) { done(id); });
}

namespace
{
void callBool(QObject *owner, QDBusMessage m, std::function<void(bool)> done)
{
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 5000), owner);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, owner, [watcher, done] {
        QDBusPendingReply<bool> reply = *watcher;
        done(!reply.isError() && reply.value());
        watcher->deleteLater();
    });
}
}

void DBusInboxSource::watchApp(const QString &appId, std::function<void(bool)> done)
{
    QDBusMessage m = call(QStringLiteral("WatchApp"));
    m << appId;
    callBool(this, m, done);
}

void DBusInboxSource::unwatchApp(const QString &appId, std::function<void(bool)> done)
{
    QDBusMessage m = call(QStringLiteral("UnwatchApp"));
    m << appId;
    callBool(this, m, done);
}

void DBusInboxSource::listWatched(std::function<void(const QStringList &)> done)
{
    run(this, call(QStringLiteral("ListWatched")), [done](const QString &json) {
        QStringList apps;
        for (const QJsonValue &v : QJsonDocument::fromJson(json.toUtf8()).array())
            apps << v.toString();
        done(apps);
    });
}

void DBusInboxSource::watchMode(std::function<void(const QString &)> done)
{
    run(this, call(QStringLiteral("GetWatchMode")), [done](const QString &mode) { done(mode); });
}

void DBusInboxSource::setCloudWatching(bool allow, std::function<void(bool)> done)
{
    QDBusMessage m = call(QStringLiteral("SetCloudWatching"));
    m << allow;
    callBool(this, m, done);
}

void DBusInboxSource::widgetChoices(std::function<void(const QString &)> done)
{
    run(this, call(QStringLiteral("ListWidgetChoices")), [done](const QString &json) { done(json); });
}

void DBusInboxSource::setWidgetShown(const QString &widget, bool shown, std::function<void(bool)> done)
{
    QDBusMessage m = call(QStringLiteral("SetWidgetShown"));
    m << widget << shown;
    callBool(this, m, done);
}
