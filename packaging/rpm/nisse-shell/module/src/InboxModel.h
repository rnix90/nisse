// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QJsonArray>
#include <QQmlEngine>
#include <QQmlParserStatus>
#include <functional>

// Where the inbox model gets its rows: the nisse daemon over D-Bus in the shell, a stand-in in the tests.
class InboxSource : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
public:
    using QObject::QObject;
    virtual void list(const QStringList &states, std::function<void(const QString &json)> done) = 0;
    virtual void setState(const QString &id, const QString &state, std::function<void(bool ok)> done) = 0;
    virtual void undoLast(std::function<void(const QString &id)> done) = 0;
    // The watch list (the apps whose windows the AI reads): the daemon's WatchApp, UnwatchApp and ListWatched
    virtual void watchApp(const QString &appId, std::function<void(bool ok)> done) = 0;
    virtual void unwatchApp(const QString &appId, std::function<void(bool ok)> done) = 0;
    virtual void listWatched(std::function<void(const QStringList &apps)> done) = 0;
    // Who reads the watched windows (local, cloud, slow-local, ask or off) and the person's answer to the one question about a cloud AI
    virtual void watchMode(std::function<void(const QString &mode)> done) = 0;
    virtual void setCloudWatching(bool allow, std::function<void(bool ok)> done) = 0;
    // The widgets the person turned on or off, as JSON {id: true or false}; a paired phone shares them (N-940d)
    virtual void widgetChoices(std::function<void(const QString &json)> done) = 0;
    virtual void setWidgetShown(const QString &widget, bool shown, std::function<void(bool ok)> done) = 0;
signals:
    void changed(); // the daemon says items were added or changed
};

// The rows of New Messages and To-Do (N-940): sender and one line per item, from the daemon's ListItems; the buttons of a row move it (To-Do, Archive, Respond) or undo.
class InboxModel : public QAbstractListModel, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QStringList states READ states WRITE setStates NOTIFY statesChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QStringList watched READ watched NOTIFY watchedChanged)
    Q_PROPERTY(QString watchMode READ watchMode NOTIFY watchModeChanged)
    // Where the rows come from; the nisse daemon unless one is given (tests give a stand-in)
    Q_PROPERTY(InboxSource *source READ source WRITE setSource NOTIFY sourceChanged)
public:
    enum Roles { ItemIdRole = Qt::UserRole + 1, SenderRole, SummaryRole, SourceRole, AtMsRole, StateRole, HereRole };
    explicit InboxModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void classBegin() override {}
    void componentComplete() override; // in QML: connect to the daemon

    QStringList states() const { return m_states; }
    void setStates(const QStringList &states);
    int count() const { return int(m_rows.size()); }
    QStringList watched() const { return m_watched; }
    QString watchMode() const { return m_watchMode; }
    // Not owned. In QML the model makes its own D-Bus source when none was given.
    void setSource(InboxSource *source);
    InboxSource *source() const { return m_source; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void archive(int row) { move(row, QStringLiteral("archived")); }
    Q_INVOKABLE void toTodo(int row) { move(row, QStringLiteral("todo")); }
    Q_INVOKABLE void answer(int row) { move(row, QStringLiteral("answered")); }
    Q_INVOKABLE void undo();
    // Puts an app on the watch list (an id as the applications list gives it, with or without .desktop) or takes it off
    Q_INVOKABLE void watchApp(const QString &appId);
    Q_INVOKABLE void unwatchApp(const QString &appId);
    Q_INVOKABLE void allowCloudWatching(bool allow);

signals:
    void statesChanged();
    void sourceChanged();
    void watchedChanged();
    void watchModeChanged();
    void countChanged();

private:
    struct Row
    {
        QString id, sender, summary, source, state;
        qint64 atMs = 0;
        QString label; // the app's name for people, given by a phone: the item was seen there
    };
    void move(int row, const QString &state);

    InboxSource *m_source = nullptr;
    QStringList m_states{QStringLiteral("new")};
    QList<Row> m_rows;
    QStringList m_watched;
    QString m_watchMode = QStringLiteral("local");
};
