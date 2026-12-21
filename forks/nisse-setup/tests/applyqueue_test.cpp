// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

// N-901j: the queue behind ChoicesUtil::applyChoice. The page stays usable while an answer is applied; answers go to the root helper one at a time
// (it applies each at once), and an answer to a choice that is still waiting replaces the waiting one.

#include "applyqueue.h"

#include <QTest>

class ApplyQueueTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void anEmptyQueueIsNotBusyAndStartsNothing()
    {
        ApplyQueue q;
        QVERIFY(!q.busy());
        QVERIFY(q.pendingIds().isEmpty());
        QVERIFY(!q.start().has_value());
    }

    void theFirstAnswerStartsAtOnceAndMarksItsChoicePending()
    {
        ApplyQueue q;
        q.enqueue(QStringLiteral("ssh"), true);
        QVERIFY(q.busy());
        QVERIFY(q.isPending(QStringLiteral("ssh")));
        QVERIFY(!q.isPending(QStringLiteral("sunshine")));
        const auto job = q.start();
        QVERIFY(job.has_value());
        QCOMPARE(job->id, QStringLiteral("ssh"));
        QCOMPARE(job->value, QVariant(true));
        QVERIFY2(q.isPending(QStringLiteral("ssh")), "a running answer is still pending");
        QVERIFY(q.busy());
    }

    void onlyOneAnswerRunsAtATime()
    {
        ApplyQueue q;
        q.enqueue(QStringLiteral("ssh"), true);
        q.enqueue(QStringLiteral("sunshine"), true);
        QVERIFY(q.start().has_value());
        QVERIFY2(!q.start().has_value(), "a second answer must wait for the first");
        QCOMPARE(q.pendingIds(), (QStringList{QStringLiteral("ssh"), QStringLiteral("sunshine")}));
    }

    void whenOneFinishesTheNextStartsInOrder()
    {
        ApplyQueue q;
        q.enqueue(QStringLiteral("a"), 1);
        q.enqueue(QStringLiteral("b"), 2);
        q.enqueue(QStringLiteral("c"), 3);
        QCOMPARE(q.start()->id, QStringLiteral("a"));
        q.finish();
        QVERIFY(!q.isPending(QStringLiteral("a")));
        QCOMPARE(q.start()->id, QStringLiteral("b"));
        q.finish();
        QCOMPARE(q.start()->id, QStringLiteral("c"));
        q.finish();
        QVERIFY(!q.busy());
        QVERIFY(!q.start().has_value());
    }

    void anAnswerToAChoiceStillWaitingReplacesTheWaitingOne()
    {
        ApplyQueue q;
        q.enqueue(QStringLiteral("a"), 1);
        q.enqueue(QStringLiteral("b"), QStringLiteral("old"));
        QVERIFY(q.start().has_value()); // a runs, b waits
        q.enqueue(QStringLiteral("b"), QStringLiteral("new"));
        QCOMPARE(q.pendingIds(), (QStringList{QStringLiteral("a"), QStringLiteral("b")}));
        q.finish();
        const auto job = q.start();
        QCOMPARE(job->id, QStringLiteral("b"));
        QCOMPARE(job->value, QVariant(QStringLiteral("new")));
        q.finish();
        QVERIFY2(!q.start().has_value(), "the replaced answer must not run as well");
    }

    void anAnswerToTheChoiceThatIsRunningWaitsForItAsItsOwnJob()
    {
        ApplyQueue q;
        q.enqueue(QStringLiteral("a"), 1);
        QVERIFY(q.start().has_value());
        q.enqueue(QStringLiteral("a"), 2);
        QCOMPARE(q.pendingIds(), QStringList{QStringLiteral("a")});
        q.finish();
        const auto job = q.start();
        QVERIFY(job.has_value());
        QCOMPARE(job->value, QVariant(2));
    }
};

QTEST_GUILESS_MAIN(ApplyQueueTest)
#include "applyqueue_test.moc"
