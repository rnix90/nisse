// SPDX-License-Identifier: GPL-2.0-or-later
#include "DBusEntrySource.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>

namespace
{
const QString kService = QStringLiteral("org.nisse.Daemon1");
const QString kPath = QStringLiteral("/org/nisse/Daemon1");

// Calls and hands on the answer; a value made by default (an empty text, false) when there is none
template<typename T>
void ask(QObject *owner, const QString &method, const QVariantList &args, std::function<void(T)> then)
{
    QDBusMessage message = QDBusMessage::createMethodCall(kService, kPath, kService, method);
    message.setArguments(args);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 5000), owner);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, owner, [watcher, then] {
        const QDBusPendingReply<T> reply = *watcher;
        then(reply.isError() ? T() : reply.value());
        watcher->deleteLater();
    });
}
}

DBusEntrySource::DBusEntrySource(QObject *parent)
    : EntrySource(parent)
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kService, kPath, kService, QStringLiteral("EntriesChanged"), this, SIGNAL(changed()));
    // a daemon that starts after the shell: ask again when it appears
    auto *watcher = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &EntrySource::changed);
}

void DBusEntrySource::list(std::function<void(const QString &)> done)
{
    ask<QString>(this, QStringLiteral("ListEntries"), {}, [done](QString json) { done(json); });
}

void DBusEntrySource::add(const QString &title, const QString &day, const QString &start, const QString &end, std::function<void(const QString &)> done)
{
    ask<QString>(this, QStringLiteral("AddEntry"), {title, day, start, end}, [done](QString id) { done(id); });
}

void DBusEntrySource::setHidden(const QString &id, bool hidden, std::function<void(bool)> done)
{
    ask<bool>(this, QStringLiteral("SetEntryHidden"), {id, hidden}, [done](bool ok) { done(ok); });
}
