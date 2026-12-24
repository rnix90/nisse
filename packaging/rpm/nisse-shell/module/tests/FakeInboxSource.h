// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// A stand-in for the nisse daemon behind the inbox model (tests only): rows in memory, every call answered at once.
#include "InboxModel.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

class FakeInboxSource : public InboxSource
{
    Q_OBJECT
public:
    struct Row
    {
        QString id, sender, summary, source, state;
        qint64 at;
        QString label = QString();
    };
    QList<Row> rows;
    QStringList lastStates;
    QList<QPair<QString, QString>> sets;
    QString undone;
    bool fail = false;

    void list(const QStringList &states, std::function<void(const QString &)> done) override
    {
        lastStates = states;
        QJsonArray a;
        for (const Row &r : std::as_const(rows))
            if (states.contains(r.state))
{
                QJsonObject o{{"id", r.id}, {"sender", r.sender}, {"summary", r.summary}, {"source", r.source}, {"at_ms", r.at}, {"state", r.state}};
                if (!r.label.isEmpty())
                    o.insert(QStringLiteral("label"), r.label);
                a.append(o);
            }
        done(fail ? QStringLiteral("not json") : QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact)));
    }
    void setState(const QString &id, const QString &state, std::function<void(bool)> done) override
    {
        sets.append({id, state});
        for (Row &r : rows)
            if (r.id == id)
                r.state = state;
        done(true);
    }
    void undoLast(std::function<void(const QString &)> done) override
    {
        undoCalls++;
        if (!sets.isEmpty() && !undone.isEmpty())
            for (Row &r : rows)
                if (r.id == undone)
                    r.state = QStringLiteral("new");
        done(undone);
    }
    int undoCalls = 0;
    QStringList watched;
    QString mode = QStringLiteral("local");
    QList<bool> cloudAnswers;

    void watchApp(const QString &appId, std::function<void(bool)> done) override
    {
        if (!watched.contains(appId))
            watched << appId;
        watched.sort();
        done(true);
    }
    void unwatchApp(const QString &appId, std::function<void(bool)> done) override
    {
        watched.removeAll(appId);
        done(true);
    }
    void listWatched(std::function<void(const QStringList &)> done) override { done(watched); }
    void watchMode(std::function<void(const QString &)> done) override { done(mode); }
    void setCloudWatching(bool allow, std::function<void(bool)> done) override
    {
        cloudAnswers << allow;
        mode = allow ? QStringLiteral("cloud") : QStringLiteral("off");
        done(true);
    }

    QJsonObject widgets;
    void widgetChoices(std::function<void(const QString &)> done) override { done(QString::fromUtf8(QJsonDocument(widgets).toJson(QJsonDocument::Compact))); }
    void setWidgetShown(const QString &widget, bool shown, std::function<void(bool)> done) override
    {
        widgets.insert(widget, shown);
        done(true);
    }

    // for the QML tests
    Q_INVOKABLE void labelLastRow(const QString &label) { rows.last().label = label; }
    Q_INVOKABLE void clearWidgets() { widgets = QJsonObject(); }
    Q_INVOKABLE void phoneShowsWidget(const QString &widget, bool shown)
    {
        widgets.insert(widget, shown);
        emit changed();
    }
    Q_INVOKABLE void clearRows() { rows.clear(); sets.clear(); undoCalls = 0; undone.clear(); }
    Q_INVOKABLE void addRow(const QString &id, const QString &sender, const QString &summary, const QString &source, const QString &state, double at)
    {
        rows.append({id, sender, summary, source, state, qint64(at)});
    }
    Q_INVOKABLE void clearWatched() { watched.clear(); mode = QStringLiteral("local"); cloudAnswers.clear(); }
    Q_INVOKABLE void setMode(const QString &m) { mode = m; }
    Q_INVOKABLE int cloudAnswerCount() const { return int(cloudAnswers.size()); }
    Q_INVOKABLE bool lastCloudAnswer() const { return !cloudAnswers.isEmpty() && cloudAnswers.last(); }
    Q_INVOKABLE QStringList watchedApps() const { return watched; }
    Q_INVOKABLE int setCount() const { return int(sets.size()); }
    Q_INVOKABLE QString lastSetId() const { return sets.isEmpty() ? QString() : sets.last().first; }
    Q_INVOKABLE QString lastSetState() const { return sets.isEmpty() ? QString() : sets.last().second; }
    Q_INVOKABLE int undoCallCount() const { return undoCalls; }
    Q_INVOKABLE void willUndo(const QString &id) { undone = id; }
};
