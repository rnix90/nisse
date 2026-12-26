// SPDX-License-Identifier: GPL-2.0-or-later
// N-940i: the rows of the Schedule box: which day an entry stands under, and what its times read like.
#include "FakeEntrySource.h"

#include <QtTest>

class ScheduleModelTest : public QObject
{
    Q_OBJECT
    const QDate today{2026, 12, 25}; // a Friday

    static qint64 at(const QDate &day, int hour, int minute = 0) { return QDateTime(day, QTime(hour, minute)).toMSecsSinceEpoch(); }
    static QStringList column(const ScheduleModel &m, int role)
    {
        QStringList out;
        for (int i = 0; i < m.rowCount(); ++i)
            out << m.data(m.index(i), role).toString();
        return out;
    }

private slots:
    void entriesStandUnderTheirDays()
    {
        FakeEntrySource s;
        s.addDays("trip", "Trip", "2026-12-24", "2026-12-26", false);
        s.addTimed("late", "Night shift", at(today.addDays(-1), 22), at(today, 6), "Mail", false);
        s.addTimed("call", "Call", at(today, 15), 0, "", false);
        s.addTimed("sync", "Team sync", at(today.addDays(1), 9, 30), at(today.addDays(1), 10), "Teams", true);
        s.addDays("off", "Offsite", "2026-12-28", "2026-12-28", true);
        s.addTimed("ny", "Kickoff", at(QDate(2027, 1, 4), 9), 0, "Mail", false);
        QString json;
        s.list([&](const QString &j) { json = j; });
        ScheduleModel m;
        m.setRows(ScheduleModel::parse(json), today);
        QCOMPARE(column(m, ScheduleModel::DayTextRole), (QStringList{"Today", "Today", "Today", "Tomorrow", "Mon, Dec 28", "Mon, Jan 4, 2027"}));
        QCOMPARE(column(m, ScheduleModel::FirstOfDayRole), (QStringList{"true", "false", "false", "true", "true", "true"}));
        QCOMPARE(column(m, ScheduleModel::TimeTextRole), (QStringList{"All Day", "10:00 PM", "3:00 PM", "9:30 AM", "All Day", "9:00 AM"}));
        QCOMPARE(column(m, ScheduleModel::DetailRole), (QStringList{"Until Tomorrow  Mail", "Until 6:00 AM  Mail", "", "Until 10:00 AM  Teams  Repeats", "", "Mail"}));
        QCOMPARE(column(m, ScheduleModel::OwnRole), (QStringList{"false", "false", "true", "false", "true", "false"}));
    }

    void whatIsNotAnEntryIsLeftOut()
    {
        const auto rows = ScheduleModel::parse(QStringLiteral(R"([{"id":"a","title":"No time"},{"title":"No id","start_ms":5},5,{"id":"b","title":"Bad day","all_day":true,"first_day":"soon"},
            {"id":"c","title":"Good","start_ms":1798470000000}])"));
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0].id, QString("c"));
        QVERIFY(ScheduleModel::parse("not json").isEmpty());
    }

    void hideAndBringBackAndNews()
    {
        FakeEntrySource s;
        s.addTimed("a", "One", at(QDate::currentDate().addDays(1), 9), 0, "Mail", false);
        ScheduleModel m;
        m.setSource(&s);
        QCOMPARE(m.count(), 1);
        m.hide(0);
        QCOMPARE(m.count(), 0);
        m.hide(0); // no such row
        m.bringBack("a");
        QCOMPARE(m.count(), 1);
        s.addTimed("b", "Two", at(QDate::currentDate().addDays(1), 10), 0, "Mail", false);
        s.say();
        QCOMPARE(m.count(), 2);
        s.silent = true;
        m.refresh();
        QCOMPARE(m.count(), 2); // no answer: what is on the screen stays
    }

    void addSaysHowItWent()
    {
        FakeEntrySource s;
        ScheduleModel m;
        m.setSource(&s);
        QSignalSpy added(&m, &ScheduleModel::added), refused(&m, &ScheduleModel::refused);
        m.add("Dentist", "2026-12-28", "soon", "");
        QCOMPARE(refused.count(), 1);
        m.add("Dentist", "2026-12-28", "3 PM", "4 PM");
        QCOMPARE(added.count(), 1);
        QCOMPARE(s.lastAdd, (QStringList{"Dentist", "2026-12-28", "3 PM", "4 PM"}));
        QCOMPARE(m.count(), 1);
    }
};

QTEST_GUILESS_MAIN(ScheduleModelTest)
#include "tst_schedulemodel.moc"
