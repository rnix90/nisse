// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// A stand-in for the nisse daemon behind the Schedule box (tests only): entries in memory, every call answered at once.
#include "ScheduleModel.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

class FakeEntrySource : public EntrySource
{
    Q_OBJECT
public:
    QJsonArray entries;
    QStringList hidden;
    QStringList lastAdd;
    bool silent = false; // the daemon does not answer

    void list(std::function<void(const QString &)> done) override
    {
        QJsonArray shown;
        for (const QJsonValue &e : std::as_const(entries))
            if (!hidden.contains(e[QStringLiteral("id")].toString()))
                shown.append(e);
        done(silent ? QString() : QString::fromUtf8(QJsonDocument(shown).toJson(QJsonDocument::Compact)));
    }
    void add(const QString &title, const QString &day, const QString &start, const QString &end, std::function<void(const QString &)> done) override
    {
        lastAdd = {title, day, start, end};
        if (start == QLatin1String("soon")) {
            done(QString());
            return;
        }
        addDays(QStringLiteral("added"), title, day, day, true);
        done(QStringLiteral("added"));
    }
    void setHidden(const QString &id, bool hide, std::function<void(bool)> done) override
    {
        hidden.removeAll(id);
        if (hide)
            hidden << id;
        done(true);
    }

    Q_INVOKABLE void clear()
    {
        entries = {};
        hidden.clear();
        lastAdd.clear();
        silent = false;
    }
    Q_INVOKABLE void addTimed(const QString &id, const QString &title, double start, double end, const QString &app, bool recurring)
    {
        entries.append(QJsonObject{{"id", id}, {"title", title}, {"all_day", false}, {"start_ms", start}, {"end_ms", end}, {"first_day", ""}, {"last_day", ""},
                                   {"origin", app.isEmpty() ? "person" : "caught"}, {"source", app.toLower()}, {"app", app}, {"recurring", recurring}, {"state", "shown"}});
    }
    Q_INVOKABLE void addDays(const QString &id, const QString &title, const QString &first, const QString &last, bool own)
    {
        entries.append(QJsonObject{{"id", id}, {"title", title}, {"all_day", true}, {"start_ms", 0}, {"end_ms", 0}, {"first_day", first}, {"last_day", last},
                                   {"origin", own ? "person" : "caught"}, {"source", own ? "" : "mail"}, {"app", own ? "" : "Mail"}, {"recurring", false}, {"state", "shown"}});
    }
    Q_INVOKABLE QStringList lastAdded() const { return lastAdd; }
    Q_INVOKABLE QStringList hiddenIds() const { return hidden; }
    Q_INVOKABLE void say() { emit changed(); }
};
