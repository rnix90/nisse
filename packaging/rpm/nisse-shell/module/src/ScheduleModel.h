// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QQmlEngine>
#include <QQmlParserStatus>
#include <QTimer>
#include <functional>

// Where the Schedule box gets its entries: the nisse daemon over D-Bus in the shell, a stand-in in the tests.
class EntrySource : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
public:
    using QObject::QObject;
    virtual void list(std::function<void(const QString &json)> done) = 0;
    // An empty id: the date or a time could not be read
    virtual void add(const QString &title, const QString &day, const QString &start, const QString &end, std::function<void(const QString &id)> done) = 0;
    virtual void setHidden(const QString &id, bool hidden, std::function<void(bool ok)> done) = 0;
signals:
    void changed(); // the daemon says the entries changed
};

// The rows of the Schedule box (N-940i): what is coming up, by day, from the daemon's ListEntries. An entry was seen in a watched app or added by the person here or on a paired device.
class ScheduleModel : public QAbstractListModel, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // Where the entries come from; the nisse daemon unless one is given (tests give a stand-in)
    Q_PROPERTY(EntrySource *source READ source WRITE setSource NOTIFY sourceChanged)
public:
    enum Roles { EntryIdRole = Qt::UserRole + 1, TitleRole, TimeTextRole, DetailRole, DayTextRole, FirstOfDayRole, OwnRole, RecurringRole };
    struct Row
    {
        QString id, title, app;
        bool allDay = false, recurring = false, own = false;
        QDateTime start, end; // of an entry with a time; the end is not valid when it is not known
        QDate firstDay, lastDay; // of an all-day one
    };
    explicit ScheduleModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void classBegin() override {}
    void componentComplete() override; // in QML: connect to the daemon, and look again every minute, because what is over goes
    int count() const { return int(m_rows.size()); }

    static QList<Row> parse(const QString &json);
    // "Today", "Tomorrow" or "Mon, Dec 28"
    static QString dayText(const QDate &day, const QDate &today);
    void setRows(const QList<Row> &rows, const QDate &today);

    void setSource(EntrySource *source); // not owned
    EntrySource *source() const { return m_source; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void hide(int row);
    Q_INVOKABLE void bringBack(const QString &id);
    // Answers with added() or refused()
    Q_INVOKABLE void add(const QString &title, const QString &day, const QString &start, const QString &end);

signals:
    void countChanged();
    void sourceChanged();
    void added();
    void refused();

private:
    QDate dayOf(const Row &row) const;

    EntrySource *m_source = nullptr;
    QList<Row> m_rows;
    QDate m_today;
    QTimer m_minute;
};
