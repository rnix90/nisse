// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ScheduleModel.h"

// The nisse daemon (org.nisse.Daemon1) as the Schedule box's source. Every call is asynchronous: a daemon that is not running must never freeze the shell.
class DBusEntrySource : public EntrySource
{
    Q_OBJECT
public:
    explicit DBusEntrySource(QObject *parent = nullptr);
    void list(std::function<void(const QString &json)> done) override;
    void add(const QString &title, const QString &day, const QString &start, const QString &end, std::function<void(const QString &id)> done) override;
    void setHidden(const QString &id, bool hidden, std::function<void(bool ok)> done) override;
};
