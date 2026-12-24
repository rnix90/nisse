// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "InboxModel.h"

// The nisse daemon (org.nisse.Daemon1) as the inbox's source. Every call is asynchronous: a daemon that is not running must never freeze the shell.
class DBusInboxSource : public InboxSource
{
    Q_OBJECT
public:
    explicit DBusInboxSource(QObject *parent = nullptr);
    void list(const QStringList &states, std::function<void(const QString &json)> done) override;
    void setState(const QString &id, const QString &state, std::function<void(bool ok)> done) override;
    void undoLast(std::function<void(const QString &id)> done) override;
    void watchApp(const QString &appId, std::function<void(bool ok)> done) override;
    void unwatchApp(const QString &appId, std::function<void(bool ok)> done) override;
    void listWatched(std::function<void(const QStringList &apps)> done) override;
    void watchMode(std::function<void(const QString &mode)> done) override;
    void setCloudWatching(bool allow, std::function<void(bool ok)> done) override;
    void widgetChoices(std::function<void(const QString &json)> done) override;
    void setWidgetShown(const QString &widget, bool shown, std::function<void(bool ok)> done) override;
};
