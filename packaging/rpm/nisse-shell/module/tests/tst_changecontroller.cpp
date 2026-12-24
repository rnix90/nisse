// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 11: the person's side of "Change This": ask, wait, see it live, answer Keep? (or let the countdown or a load failure answer).
#include "ChangeController.h"
#include "FakeChangeSource.h"

#include <QtTest>

using FakeChanges = FakeChangeSource;

class ChangeControllerTest : public QObject
{
    Q_OBJECT
private slots:
    void theControllerKnowsWhichSectionTheChangeIsFor()
    {
        FakeChanges src;
        ChangeController c;
        c.setSource(&src);
        QCOMPARE(c.section(), QString());
        QSignalSpy spy(&c, &ChangeController::sectionChanged);
        c.request("layout", "Put Actions first");
        QCOMPARE(c.section(), QString("layout"));
        QCOMPARE(spy.count(), 1);
        src.emitReady("layout", 15);
        QCOMPARE(c.section(), QString("layout"));
        src.emitReverted("layout", "The old version is back.");
        QCOMPARE(c.section(), QString("layout"));
        // a change that was started elsewhere (the daemon names its section) is shown under that section
        src.emitReady("widgets", 15);
        QCOMPARE(c.section(), QString("widgets"));
    }

    void aRequestGoesToTheDaemonAndTheStateIsWorking()
    {
        FakeChanges src;
        ChangeController c;
        c.setSource(&src);
        QCOMPARE(c.state(), QString("idle"));
        c.request("widgets", "  Make the clock bigger ");
        QCOMPARE(src.lastSection, QString("widgets"));
        QCOMPARE(src.lastText, QString("Make the clock bigger"));
        QCOMPARE(c.state(), QString("working"));
    }

    void anEmptyRequestIsNotSent()
    {
        FakeChanges src;
        ChangeController c;
        c.setSource(&src);
        c.request("widgets", "   ");
        QCOMPARE(c.state(), QString("idle"));
        QVERIFY(src.lastSection.isEmpty());
    }

    void aRefusalIsShownInWords()
    {
        FakeChanges src;
        src.beginReply = R"({"ok":false,"error":"Another change is waiting for your answer."})";
        ChangeController c;
        c.setSource(&src);
        c.request("widgets", "x");
        QCOMPARE(c.state(), QString("idle"));
        QCOMPARE(c.message(), QString("Another change is waiting for your answer."));
    }

    void unreadableReplyIsAFailureNotACrash()
    {
        FakeChanges src;
        src.beginReply = "";
        ChangeController c;
        c.setSource(&src);
        c.request("widgets", "x");
        QCOMPARE(c.state(), QString("idle"));
        QVERIFY(!c.message().isEmpty());
    }

    void readyShowsTheKeepBarWithTheSecondsAndReloadsTheWidgets()
    {
        FakeChanges src;
        ChangeController c;
        c.setSource(&src);
        QSignalSpy shown(&c, &ChangeController::shown);
        c.request("widgets", "x");
        src.emitReady("widgets", 15);
        QCOMPARE(c.state(), QString("keep"));
        QCOMPARE(c.secondsLeft(), 15);
        QCOMPARE(shown.count(), 1);
    }

    void theCountdownTicksDown()
    {
        FakeChanges src;
        ChangeController c;
        c.setSource(&src);
        c.request("widgets", "x");
        src.emitReady("widgets", 15);
        c.tick();
        c.tick();
        QCOMPARE(c.secondsLeft(), 13);
    }

    void yesAndNoAreSentAndEndTheBar()
    {
        FakeChanges src;
        ChangeController c;
        c.setSource(&src);
        QSignalSpy settled(&c, &ChangeController::settled);
        c.request("widgets", "x");
        src.emitReady("widgets", 15);
        c.keep(true);
        QCOMPARE(src.answers, QList<bool>({true}));
        QCOMPARE(c.state(), QString("idle"));
        QCOMPARE(settled.count(), 1);
        c.request("widgets", "y");
        src.emitReady("widgets", 15);
        c.keep(false);
        QCOMPARE(src.answers, QList<bool>({true, false}));
    }

    void aRevertFromTheDaemonEndsTheBarAndSaysWhy()
    {
        FakeChanges src;
        ChangeController c;
        c.setSource(&src);
        QSignalSpy settled(&c, &ChangeController::settled);
        c.request("widgets", "x");
        src.emitReady("widgets", 15);
        src.emitReverted("widgets", "There was no answer, so the old version is back.");
        QCOMPARE(c.state(), QString("idle"));
        QCOMPARE(c.message(), QString("There was no answer, so the old version is back."));
        QCOMPARE(settled.count(), 1); // the widgets are reloaded
    }

    void aWidgetThatFailsToLoadIsReportedAtOnce()
    {
        FakeChanges src;
        ChangeController c;
        c.setSource(&src);
        c.request("widgets", "x");
        src.emitReady("widgets", 15);
        c.reportLoadProblem();
        QCOMPARE(src.loadFailedCalls, 1);
    }

    void readyForAChangeNobodyAskedForIsStillShown()
    {
        // another shell on this account (or a restart) may be the one that asked: the bar still appears
        FakeChanges src;
        ChangeController c;
        c.setSource(&src);
        src.emitReady("widgets", 10);
        QCOMPARE(c.state(), QString("keep"));
        QCOMPARE(c.secondsLeft(), 10);
    }
};

QTEST_GUILESS_MAIN(ChangeControllerTest)
#include "tst_changecontroller.moc"
