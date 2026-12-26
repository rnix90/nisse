// SPDX-License-Identifier: GPL-2.0-or-later
#include "ScheduleModel.h"

#include "DBusEntrySource.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>

ScheduleModel::ScheduleModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_today(QDate::currentDate())
{
    m_minute.setInterval(60 * 1000);
    connect(&m_minute, &QTimer::timeout, this, &ScheduleModel::refresh);
}

void ScheduleModel::componentComplete()
{
    if (!m_source)
        setSource(new DBusEntrySource(this));
    m_minute.start();
}

void ScheduleModel::setSource(EntrySource *source)
{
    if (m_source == source)
        return;
    if (m_source)
        disconnect(m_source, nullptr, this, nullptr);
    m_source = source;
    if (m_source)
        connect(m_source, &EntrySource::changed, this, &ScheduleModel::refresh);
    emit sourceChanged();
    refresh();
}

int ScheduleModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QHash<int, QByteArray> ScheduleModel::roleNames() const
{
    return {{EntryIdRole, "entryId"}, {TitleRole, "title"}, {TimeTextRole, "timeText"}, {DetailRole, "detail"},
            {DayTextRole, "dayText"}, {FirstOfDayRole, "firstOfDay"}, {OwnRole, "own"}, {RecurringRole, "recurring"}};
}

static QString clock(const QTime &time)
{
    return QLocale::c().toString(time, QStringLiteral("h:mm AP"));
}

// The day a row stands under: its first, or today for one that began before
QDate ScheduleModel::dayOf(const Row &row) const
{
    return qMax(row.allDay ? row.firstDay : row.start.date(), m_today);
}

QString ScheduleModel::dayText(const QDate &day, const QDate &today)
{
    if (day == today)
        return QStringLiteral("Today");
    if (day == today.addDays(1))
        return QStringLiteral("Tomorrow");
    return QLocale::c().toString(day, day.year() == today.year() ? QStringLiteral("ddd, MMM d") : QStringLiteral("ddd, MMM d, yyyy"));
}

QVariant ScheduleModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const Row &r = m_rows[index.row()];
    switch (role) {
    case EntryIdRole: return r.id;
    case TitleRole: return r.title;
    case TimeTextRole: return r.allDay ? QStringLiteral("All Day") : clock(r.start.time());
    case DetailRole: {
        QStringList parts;
        if (r.allDay && r.lastDay > dayOf(r))
            parts << QStringLiteral("Until ") + dayText(r.lastDay, m_today);
        else if (!r.allDay && r.end.isValid())
            parts << QStringLiteral("Until ") + clock(r.end.time());
        if (!r.app.isEmpty())
            parts << r.app;
        if (r.recurring)
            parts << QStringLiteral("Repeats");
        return parts.join(QStringLiteral("  "));
    }
    case DayTextRole: return dayText(dayOf(r), m_today);
    case FirstOfDayRole: return index.row() == 0 || dayOf(m_rows[index.row() - 1]) != dayOf(r);
    case OwnRole: return r.own;
    case RecurringRole: return r.recurring;
    }
    return {};
}

QList<ScheduleModel::Row> ScheduleModel::parse(const QString &json)
{
    QList<Row> rows;
    const QJsonArray all = QJsonDocument::fromJson(json.toUtf8()).array();
    for (const QJsonValue &v : all) {
        const QJsonObject o = v.toObject();
        Row r;
        r.id = o.value(QStringLiteral("id")).toString();
        r.title = o.value(QStringLiteral("title")).toString();
        r.app = o.value(QStringLiteral("app")).toString();
        r.allDay = o.value(QStringLiteral("all_day")).toBool();
        r.recurring = o.value(QStringLiteral("recurring")).toBool();
        r.own = o.value(QStringLiteral("origin")).toString() == QLatin1String("person");
        const qint64 start = o.value(QStringLiteral("start_ms")).toInteger(), end = o.value(QStringLiteral("end_ms")).toInteger();
        if (start > 0)
            r.start = QDateTime::fromMSecsSinceEpoch(start);
        if (end > 0)
            r.end = QDateTime::fromMSecsSinceEpoch(end);
        r.firstDay = QDate::fromString(o.value(QStringLiteral("first_day")).toString(), Qt::ISODate);
        r.lastDay = QDate::fromString(o.value(QStringLiteral("last_day")).toString(), Qt::ISODate);
        if (r.id.isEmpty() || r.title.isEmpty() || (r.allDay ? !r.firstDay.isValid() : !r.start.isValid()))
            continue;
        rows.append(r);
    }
    return rows;
}

void ScheduleModel::setRows(const QList<Row> &rows, const QDate &today)
{
    const int before = int(m_rows.size());
    beginResetModel();
    m_rows = rows;
    m_today = today;
    endResetModel();
    if (before != int(m_rows.size()))
        emit countChanged();
}

void ScheduleModel::refresh()
{
    if (!m_source)
        return;
    m_source->list([this](const QString &json) {
        if (QJsonDocument::fromJson(json.toUtf8()).isArray()) // no answer: what is on the screen stays
            setRows(parse(json), QDate::currentDate());
    });
}

void ScheduleModel::hide(int row)
{
    if (m_source && row >= 0 && row < m_rows.size())
        m_source->setHidden(m_rows[row].id, true, [this](bool) { refresh(); });
}

void ScheduleModel::bringBack(const QString &id)
{
    if (m_source)
        m_source->setHidden(id, false, [this](bool) { refresh(); });
}

void ScheduleModel::add(const QString &title, const QString &day, const QString &start, const QString &end)
{
    if (!m_source)
        return;
    m_source->add(title, day, start, end, [this](const QString &id) {
        if (id.isEmpty()) {
            emit refused();
            return;
        }
        refresh();
        emit added();
    });
}
