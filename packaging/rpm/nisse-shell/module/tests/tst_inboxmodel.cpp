// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 8: the rows of New Messages and To-Do. The daemon is a stand-in source; the D-Bus one is checked in the live session.
#include "FakeInboxSource.h"
#include "InboxModel.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

using FakeSource = FakeInboxSource;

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

    void theSourceCanBeSetAsAProperty()
    {
        InboxModel m;
        QSignalSpy spy(&m, &InboxModel::sourceChanged);
        m.setProperty("source", QVariant::fromValue(static_cast<QObject *>(&src)));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(m.rowCount(), 2);
        QCOMPARE(m.source(), &src);
    }

    void watchingAnAppIsAskedOfTheDaemonAndTheListIsKept()
    {
        InboxModel m;
        m.setSource(&src);
        QSignalSpy spy(&m, &InboxModel::watchedChanged);
        QVERIFY(m.watched().isEmpty());
        m.watchApp("org.kde.kmail2");
        m.watchApp("teams");
        QCOMPARE(src.watched, QStringList({"org.kde.kmail2", "teams"}));
        QCOMPARE(m.watched(), QStringList({"org.kde.kmail2", "teams"}));
        QVERIFY(spy.count() >= 1);
        m.unwatchApp("teams");
        QCOMPARE(m.watched(), QStringList({"org.kde.kmail2"}));
    }

    void anIdWithTheDesktopSuffixIsWatchedWithoutIt()
    {
        InboxModel m;
        m.setSource(&src);
        m.watchApp("org.kde.kmail2.desktop"); // what the applications list calls it
        QCOMPARE(src.watched, QStringList({"org.kde.kmail2"}));
    }

    void theWatchModeIsReadAndTheCloudAnswerIsSent()
    {
        InboxModel m;
        src.mode = "ask";
        m.setSource(&src);
        QCOMPARE(m.watchMode(), QString("ask"));
        QSignalSpy spy(&m, &InboxModel::watchModeChanged);
        m.allowCloudWatching(true);
        QCOMPARE(src.cloudAnswers, QList<bool>({true}));
        QCOMPARE(m.watchMode(), QString("cloud"));
        QVERIFY(spy.count() >= 1);
        m.allowCloudWatching(false);
        QCOMPARE(m.watchMode(), QString("off"));
    }
};

QTEST_GUILESS_MAIN(InboxModelTest)
#include "tst_inboxmodel.moc"
