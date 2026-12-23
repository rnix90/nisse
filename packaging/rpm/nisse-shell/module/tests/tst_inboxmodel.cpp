// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 8: the rows of New Messages and To-Do. The daemon is a stand-in source; the D-Bus one is checked in the live session.
#include "InboxModel.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

class FakeSource : public InboxSource
{
public:
    struct Row { QString id, sender, summary, source, state; qint64 at; };
    QList<Row> rows;
    QStringList lastStates;
    QList<QPair<QString, QString>> sets;
    QString undone;
    bool fail = false;

    void list(const QStringList &states, std::function<void(const QString &)> done) override
    {
        lastStates = states;
        QJsonArray a;
        for (const Row &r : rows)
            if (states.contains(r.state))
                a.append(QJsonObject{{"id", r.id}, {"sender", r.sender}, {"summary", r.summary}, {"source", r.source}, {"at_ms", r.at}, {"state", r.state}});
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
    void undoLast(std::function<void(const QString &)> done) override { done(undone); }
};

class InboxModelTest : public QObject
{
    Q_OBJECT
    FakeSource src;
    void fill()
    {
        src.rows = {{"a", "Dana", "Standup in 10", "Teams", "new", 2000}, {"b", "Ann", "Invoice", "Mail", "new", 1000}, {"c", "Bo", "Parked", "Mail", "todo", 500}};
    }
private slots:
    void init()
    {
        src.rows.clear();
        src.sets.clear();
        src.undone.clear();
        src.lastStates.clear();
        src.fail = false;
        fill();
    }

    void showsTheNewItemsNewestFirstWithTheirFields()
    {
        InboxModel m;
        m.setSource(&src);
        QCOMPARE(m.rowCount(), 2);
        QCOMPARE(m.data(m.index(0), InboxModel::SenderRole).toString(), QString("Dana"));
        QCOMPARE(m.data(m.index(0), InboxModel::SummaryRole).toString(), QString("Standup in 10"));
        QCOMPARE(m.data(m.index(0), InboxModel::SourceRole).toString(), QString("Teams"));
        QCOMPARE(m.data(m.index(0), InboxModel::AtMsRole).toLongLong(), qint64(2000));
        QCOMPARE(m.data(m.index(1), InboxModel::ItemIdRole).toString(), QString("b"));
        QCOMPARE(src.lastStates, QStringList({"new"}));
    }

    void theStatesPropertyChoosesWhatIsListed()
    {
        InboxModel m;
        m.setSource(&src);
        m.setStates({"todo"});
        QCOMPARE(m.rowCount(), 1);
        QCOMPARE(m.data(m.index(0), InboxModel::ItemIdRole).toString(), QString("c"));
    }

    void archiveToTodoAndAnswerMoveTheItemAndRefresh()
    {
        InboxModel m;
        m.setSource(&src);
        m.archive(0);
        QCOMPARE(src.sets.last(), qMakePair(QString("a"), QString("archived")));
        QCOMPARE(m.rowCount(), 1);
        m.toTodo(0);
        QCOMPARE(src.sets.last(), qMakePair(QString("b"), QString("todo")));
        QCOMPARE(m.rowCount(), 0);
        src.rows[0].state = "new";
        m.refresh();
        m.answer(0);
        QCOMPARE(src.sets.last(), qMakePair(QString("a"), QString("answered")));
    }

    void undoAsksTheSourceAndRefreshes()
    {
        InboxModel m;
        m.setSource(&src);
        m.archive(0);
        QCOMPARE(m.rowCount(), 1);
        src.rows[0].state = "new"; // what the daemon's undo does
        src.undone = "a";
        m.undo();
        QCOMPARE(m.rowCount(), 2);
    }

    void aBadRowNumberDoesNothing()
    {
        InboxModel m;
        m.setSource(&src);
        m.archive(-1);
        m.archive(9);
        QVERIFY(src.sets.isEmpty());
    }

    void unreadableAnswersLeaveAnEmptyListNotACrash()
    {
        InboxModel m;
        src.fail = true;
        m.setSource(&src);
        QCOMPARE(m.rowCount(), 0);
    }

    void countChangedIsSignalledWhenTheListChanges()
    {
        InboxModel m;
        m.setSource(&src);
        QSignalSpy spy(&m, &InboxModel::countChanged);
        m.archive(0);
        QVERIFY(spy.count() >= 1);
        QCOMPARE(m.count(), 1);
    }
};

QTEST_GUILESS_MAIN(InboxModelTest)
#include "tst_inboxmodel.moc"
