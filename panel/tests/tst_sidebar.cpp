// SPDX-License-Identifier: GPL-2.0-or-later
// The panel as a docked sidebar (N-415a): the rules for when it is open, how it slides, and the pointer-at-the-edge trigger.
// The sidebar is a layer-shell surface docked on the right screen edge; its margin is what slides it (0 = fully shown, minus
// its width = fully out of sight). This test drives the rules with a fake margin sink; the real surface is checked in the live
// session (tools/vm/sidebar_spike.py).
#include "Sidebar.h"

#include <QSignalSpy>
#include <QtTest>

class SidebarTest : public QObject
{
    Q_OBJECT
private:
    QList<int> margins;
    std::unique_ptr<Sidebar> make(int animationMs = 0, int dwellMs = 20)
    {
        margins.clear();
        auto s = std::make_unique<Sidebar>(420, [this](int m) { margins.append(m); });
        s->setAnimationMs(animationMs);
        s->setDwellMs(dwellMs);
        return s;
    }

private slots:
    void itStartsClosedAndFullyOutOfSight()
    {
        auto s = make();
        QVERIFY(!s->isOpen());
        QCOMPARE(s->margin(), -420);
        QCOMPARE(margins.last(), -420);
    }

    void showOpensItFullyAndHideClosesItAgain()
    {
        auto s = make();
        QSignalSpy changed(s.get(), &Sidebar::openChanged);
        s->show();
        QVERIFY(s->isOpen());
        QCOMPARE(s->margin(), 0);
        s->hide();
        QVERIFY(!s->isOpen());
        QCOMPARE(s->margin(), -420);
        QCOMPARE(changed.count(), 2);
    }

    void toggleFlipsItBothWays()
    {
        auto s = make();
        s->toggle();
        QVERIFY(s->isOpen());
        s->toggle();
        QVERIFY(!s->isOpen());
    }

    void showWhileOpenOnlyAsksForFocus()
    {
        // an approval notice clicked while the sidebar is already out: nothing slides, the panel just takes focus
        auto s = make();
        s->show();
        QSignalSpy changed(s.get(), &Sidebar::openChanged);
        QSignalSpy focus(s.get(), &Sidebar::activateRequested);
        s->show();
        QCOMPARE(changed.count(), 0);
        QCOMPARE(focus.count(), 1);
    }

    void showFromClosedAsksForFocusToo()
    {
        auto s = make();
        QSignalSpy focus(s.get(), &Sidebar::activateRequested);
        s->show();
        QCOMPARE(focus.count(), 1);
    }

    void hidingWhileClosedDoesNothing()
    {
        auto s = make();
        QSignalSpy changed(s.get(), &Sidebar::openChanged);
        s->hide();
        QCOMPARE(changed.count(), 0);
        QVERIFY(!s->isOpen());
    }

    void itSlidesThroughTheMarginsInsteadOfJumping()
    {
        auto s = make(80);
        margins.clear();
        s->show();
        QVERIFY(s->isOpen()); // the state flips at once, the picture follows
        QTRY_COMPARE_WITH_TIMEOUT(s->margin(), 0, 2000);
        QVERIFY2(margins.size() >= 3, "the slide went through intermediate margins");
        for (int i = 1; i < margins.size(); ++i)
            QVERIFY2(margins[i] >= margins[i - 1], "the margin only moves toward open");
        QVERIFY(margins.first() < 0 && margins.last() == 0);
    }

    void closingHalfwayThroughOpeningStartsFromWhereItIs()
    {
        auto s = make(400);
        s->show();
        QTRY_VERIFY_WITH_TIMEOUT(s->margin() > -300, 2000); // partway out
        const int before = s->margin();
        margins.clear();
        s->hide();
        QVERIFY(!margins.isEmpty());
        QVERIFY2(margins.first() <= before && margins.first() >= before - 200, "the reverse slide starts where the surface is, no jump");
        for (int m : margins)
            QVERIFY2(m >= -420 && m <= before, "no value outside the slide from where it is to closed");
        QTRY_COMPARE_WITH_TIMEOUT(s->margin(), -420, 3000);
    }

    void thePointerAtTheEdgeOpensItAfterAShortDwell()
    {
        auto s = make(0, 30);
        QSignalSpy changed(s.get(), &Sidebar::openChanged);
        QSignalSpy focus(s.get(), &Sidebar::activateRequested);
        s->edgeEntered();
        QVERIFY(!s->isOpen()); // not at once: a pointer only passing by must not pop it open
        QTRY_VERIFY_WITH_TIMEOUT(s->isOpen(), 1000);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(focus.count(), 0); // opened by the pointer: it must not steal the keyboard from what you are typing
    }

    void leavingTheEdgeBeforeTheDwellCancelsIt()
    {
        auto s = make(0, 60);
        s->edgeEntered();
        QTest::qWait(10);
        s->edgeLeft();
        QTest::qWait(120);
        QVERIFY(!s->isOpen());
    }

    void theEdgeDoesNothingWhileItIsOpenAndNeverClosesIt()
    {
        auto s = make(0, 20);
        s->show();
        QSignalSpy changed(s.get(), &Sidebar::openChanged);
        s->edgeEntered();
        QTest::qWait(80);
        s->edgeLeft();
        QTest::qWait(40);
        QVERIFY(s->isOpen());
        QCOMPARE(changed.count(), 0);
    }

    // ---- N-415c (Bert, 2026-12-21): a panel opened by the pointer at the edge slides away when the pointer leaves it; any other way of
    // opening still stays open until closed. Decided: half a second to leave (here a few tens of ms), typed text and keyboard focus keep it
    // open, a click inside does not pin it.
    std::unique_ptr<Sidebar> makeEdgeOpened(int leaveMs = 40)
    {
        auto s = make(0, 20);
        s->setLeaveMs(leaveMs);
        s->edgeEntered();
        for (int i = 0; i < 100 && !s->isOpen(); ++i)
            QTest::qWait(10);
        return s; // (an edge that did not open it makes the test that uses this fail on its own first check)
    }

    void anEdgeOpenedSidebarSlidesAwayAfterThePointerLeavesTheEdge()
    {
        auto s = makeEdgeOpened(60);
        s->edgeLeft(); // the pointer moved away from the screen edge, and it is not over the panel
        QTest::qWait(20);
        QVERIFY2(s->isOpen(), "not at once: a slip off the edge must not close it");
        QTRY_VERIFY_WITH_TIMEOUT(!s->isOpen(), 1000);
    }

    void itStaysWhileThePointerIsOnTheEdgeAndNeverLeavesIt()
    {
        auto s = makeEdgeOpened(30);
        QTest::qWait(150);
        QVERIFY(s->isOpen());
    }

    void comingBackWithinTheDelayKeepsItOpen()
    {
        auto s = makeEdgeOpened(80);
        s->edgeLeft();
        QTest::qWait(20);
        s->edgeEntered();
        QTest::qWait(200);
        QVERIFY(s->isOpen());
    }

    void thePointerOverThePanelKeepsItOpenAndLeavingItStartsTheClock()
    {
        auto s = makeEdgeOpened(40);
        s->pointerEntered();
        s->edgeLeft(); // from the edge strip into the panel
        QTest::qWait(150);
        QVERIFY2(s->isOpen(), "the pointer is over the panel");
        s->pointerLeft();
        QTRY_VERIFY_WITH_TIMEOUT(!s->isOpen(), 1000);
    }

    void textTypedInTheAskBoxKeepsItOpenUntilItIsGone()
    {
        auto s = makeEdgeOpened(40);
        s->setTyping(true);
        s->edgeLeft();
        QTest::qWait(150);
        QVERIFY2(s->isOpen(), "a question being typed is not lost to a mouse move");
        s->setTyping(false); // sent or cleared
        QTRY_VERIFY_WITH_TIMEOUT(!s->isOpen(), 1000);
    }

    void keyboardFocusKeepsItOpenAndAClickInsideDoesNotPinIt()
    {
        auto s = makeEdgeOpened(40);
        s->panelPressed(); // clicked in it, which gives it the keyboard
        s->setFocused(true);
        s->edgeLeft();
        QTest::qWait(150);
        QVERIFY2(s->isOpen(), "while it has the keyboard");
        s->setFocused(false); // clicked elsewhere
        QTRY_VERIFY_WITH_TIMEOUT(!s->isOpen(), 1000); // not pinned: it still slides away
    }

    void keyboardFocusThatCameWithoutAClickDoesNotKeepItOpen()
    {
        // live check 2026-11-19: KWin hands a layer surface the keyboard when it appears under the pointer, which is how the edge opens it.
        // That is not use: if it counted, a panel the pointer opened would never slide away.
        auto s = makeEdgeOpened(40);
        s->setFocused(true);
        s->edgeLeft();
        QTRY_VERIFY_WITH_TIMEOUT(!s->isOpen(), 1000);
    }

    void aClickInsideThenLosingFocusForgetsTheClick()
    {
        auto s = makeEdgeOpened(40);
        s->panelPressed();
        s->setFocused(true);
        s->setFocused(false);
        s->setFocused(true); // focus again later without a click
        s->edgeLeft();
        QTRY_VERIFY_WITH_TIMEOUT(!s->isOpen(), 1000);
    }

    void aSidebarOpenedAnyOtherWayStaysOpenWhateverThePointerDoes()
    {
        for (int how = 0; how < 3; ++how) {
            auto s = make(0, 20);
            s->setLeaveMs(20);
            if (how == 0)
                s->show();
            else if (how == 1)
                s->toggle();
            else
                s->reveal();
            s->pointerEntered();
            s->pointerLeft();
            s->edgeEntered();
            s->edgeLeft();
            QTest::qWait(120);
            QVERIFY2(s->isOpen(), qPrintable(QString::number(how)));
        }
    }

    void openingItOnPurposeWhileItIsEdgeOpenMakesItStay()
    {
        // the tray click, the shortcut or a notice click on a panel the pointer opened: now it is wanted, so it stays
        auto s = makeEdgeOpened(30);
        s->show();
        s->edgeLeft();
        QTest::qWait(120);
        QVERIFY(s->isOpen());
    }

    void closingItForgetsHowItWasOpened()
    {
        auto s = makeEdgeOpened(30);
        s->hide();
        s->show(); // opened on purpose this time
        s->edgeLeft();
        QTest::qWait(120);
        QVERIFY(s->isOpen());
    }

    void aSurfaceThatWasHiddenSendsNoLeaveSoClosingForgetsWhereThePointerWas()
    {
        auto s = makeEdgeOpened(30);
        s->pointerEntered();
        s->hide(); // unmapped while the pointer was over it: no leave event ever comes
        s->edgeEntered();
        for (int i = 0; i < 100 && !s->isOpen(); ++i)
            QTest::qWait(10);
        QVERIFY(s->isOpen());
        s->edgeLeft();
        QTRY_VERIFY_WITH_TIMEOUT(!s->isOpen(), 1000);
    }

    void typingIsAPropertySoTheQmlCanBindIt()
    {
        auto s = make();
        QVERIFY(s->property("typing").isValid());
        QVERIFY(s->setProperty("typing", true));
        QCOMPARE(s->property("typing").toBool(), true);
    }

    void theEventsOfAClosedSidebarDoNothing()
    {
        auto s = make(0, 20);
        s->setLeaveMs(10);
        QSignalSpy changed(s.get(), &Sidebar::openChanged);
        s->pointerLeft();
        s->edgeLeft();
        s->setTyping(true);
        s->setTyping(false);
        s->setFocused(false);
        QTest::qWait(60);
        QVERIFY(!s->isOpen());
        QCOMPARE(changed.count(), 0);
    }

    void escapeClosesAnOpenSidebarAndIgnoresAClosedOne()
    {
        auto s = make();
        s->escapePressed();
        QVERIFY(!s->isOpen());
        s->show();
        s->escapePressed();
        QVERIFY(!s->isOpen());
    }

    void itStaysOpenUntilClosed()
    {
        // Bert's rule (2026-11-19): no closing when focus leaves; only a trigger or Escape closes it
        auto s = make();
        s->show();
        s->focusLost();
        QVERIFY(s->isOpen());
    }

    // Closed means UNMAPPED and every open maps the surface fresh: KWin activates a layer surface when it is shown, but did not honor
    // a later activation request (live check 2026-11-19: the Wayland trace showed one keyboard enter, at the first map, and no key
    // ever after). So the window is shown before the slide starts and hidden when the slide out has finished.
    void opensByMappingTheSurfaceBeforeItSlidesIn()
    {
        auto s = make(0);
        QSignalSpy map(s.get(), &Sidebar::mapRequested);
        QSignalSpy unmap(s.get(), &Sidebar::unmapRequested);
        s->show();
        QCOMPARE(map.count(), 1);
        QCOMPARE(unmap.count(), 0);
        s->hide();
        QCOMPARE(unmap.count(), 1);
    }

    void theSurfaceIsMappedBeforeTheFirstMarginMoves()
    {
        auto s = make(0);
        QStringList order;
        QObject::connect(s.get(), &Sidebar::mapRequested, [&] { order << QStringLiteral("map"); });
        auto s2 = std::make_unique<Sidebar>(420, [&](int) { order << QStringLiteral("margin"); });
        s2->setAnimationMs(0);
        QObject::connect(s2.get(), &Sidebar::mapRequested, [&] { order << QStringLiteral("map"); });
        order.clear();
        s2->show();
        QVERIFY(order.size() >= 2);
        QCOMPARE(order.first(), QStringLiteral("map"));
    }

    void anAnimatedCloseUnmapsOnlyWhenTheSlideEnds()
    {
        auto s = make(80);
        s->show();
        QTRY_COMPARE_WITH_TIMEOUT(s->margin(), 0, 2000);
        QSignalSpy unmap(s.get(), &Sidebar::unmapRequested);
        s->hide();
        QCOMPARE(unmap.count(), 0); // still sliding
        QTRY_COMPARE_WITH_TIMEOUT(unmap.count(), 1, 2000);
        QCOMPARE(s->margin(), -420);
    }

    void openingAgainDuringTheSlideOutNeverUnmaps()
    {
        auto s = make(200);
        s->show();
        QTRY_VERIFY_WITH_TIMEOUT(s->margin() > -100, 2000);
        QSignalSpy unmap(s.get(), &Sidebar::unmapRequested);
        s->hide();
        QTest::qWait(30);
        s->show(); // changed its mind mid slide
        QTRY_COMPARE_WITH_TIMEOUT(s->margin(), 0, 3000);
        QCOMPARE(unmap.count(), 0);
        QVERIFY(s->isOpen());
    }

    void hidingAClosedSidebarDoesNotUnmapAgain()
    {
        auto s = make(0);
        QSignalSpy unmap(s.get(), &Sidebar::unmapRequested);
        s->hide();
        QCOMPARE(unmap.count(), 0);
    }

    void theEdgeRevealMapsToo()
    {
        auto s = make(0, 20);
        QSignalSpy map(s.get(), &Sidebar::mapRequested);
        s->edgeEntered();
        QTRY_COMPARE_WITH_TIMEOUT(map.count(), 1, 1000);
    }

    void theWindowIsActiveOnlyWhenOpenAndFocused()
    {
        // the rule for holding back the desktop notice (N-205): the sidebar must be open AND the panel focused
        auto s = make();
        QVERIFY(!s->isViewing(true));
        s->show();
        QVERIFY(s->isViewing(true));
        QVERIFY(!s->isViewing(false));
        s->hide();
        QVERIFY(!s->isViewing(true));
    }

    // N-940: in the AI Native shell the panel is the third column: pinned, always out, and it keeps its width so the columns beside it shrink.
    void pinnedOpensItAndKeepsItOpen()
    {
        auto s = make();
        QSignalSpy changed(s.get(), &Sidebar::pinnedChanged);
        s->setPinned(true);
        QVERIFY(s->isPinned());
        QVERIFY(s->isOpen());
        QCOMPARE(s->margin(), 0);
        QCOMPARE(changed.count(), 1);
        s->setPinned(true); // the same again says nothing
        QCOMPARE(changed.count(), 1);
    }

    void pinnedStaysOpenOnEscapeHideToggleAndFocusLoss()
    {
        auto s = make();
        s->setPinned(true);
        s->escapePressed();
        QVERIFY(s->isOpen());
        s->hide();
        QVERIFY(s->isOpen());
        s->toggle();
        QVERIFY(s->isOpen());
        s->setFocused(true);
        s->focusLost();
        QVERIFY(s->isOpen());
        QCOMPARE(s->margin(), 0);
    }

    void pinnedReservesItsWidthAndUnpinnedDoesNot()
    {
        auto s = make();
        QCOMPARE(s->exclusiveZone(), 0);
        s->setPinned(true);
        QCOMPARE(s->exclusiveZone(), 420);
        s->setPinned(false);
        QCOMPARE(s->exclusiveZone(), 0);
    }

    // the screen changes under it (another scale, another monitor): the pinned panel follows, or the column under it shows beside it (seen 2026-12-26 at 90 %)
    void aNewScreenWidthReachesThePinnedPanel()
    {
        auto s = std::make_unique<Sidebar>(420, [](int) {});
        s->setPinnedWidth(341);
        s->setPinned(true);
        QCOMPARE(s->width(), 341);
        QSignalSpy changed(s.get(), &Sidebar::widthChanged);
        s->setPinnedWidth(379);
        QCOMPARE(s->width(), 379);
        QCOMPARE(changed.count(), 1);
        s->setPinned(false);
        QCOMPARE(s->width(), 420);
        s->setPinnedWidth(500);
        QCOMPARE(s->width(), 420); // not pinned: nothing to follow
    }

    // the three columns are the same width: pinned, the panel is a third of the screen; unpinned it is the slide-in sidebar again
    void pinnedTakesTheThirdColumnWidthAndGivesItBack()
    {
        auto s = make();
        QSignalSpy resized(s.get(), &Sidebar::widthChanged);
        s->setPinnedWidth(640);
        QCOMPARE(s->width(), 420); // not pinned yet
        s->setPinned(true);
        QCOMPARE(s->width(), 640);
        QCOMPARE(s->exclusiveZone(), 640);
        QCOMPARE(s->margin(), 0);
        QCOMPARE(resized.count(), 1);
        s->setPinned(false);
        QCOMPARE(s->width(), 420);
        QCOMPARE(s->exclusiveZone(), 0);
        QCOMPARE(resized.count(), 2);
    }

    void aHiddenSidebarStaysOutOfSightWhenItsWidthChanges()
    {
        auto s = make();
        s->setPinnedWidth(640);
        QCOMPARE(s->margin(), -420);
        s->setPinned(true);
        s->setPinned(false);
        s->hide();
        QTRY_COMPARE_WITH_TIMEOUT(s->margin(), -420, 1000);
    }

    void unpinnedBehavesAsBeforeAndStaysOutUntilClosed()
    {
        auto s = make();
        s->setPinned(true);
        s->setPinned(false);
        QVERIFY(!s->isPinned());
        QVERIFY(s->isOpen()); // it was out: it stays out, like one opened on purpose
        s->escapePressed();
        QVERIFY(!s->isOpen());
        QCOMPARE(s->margin(), -420);
    }

    void pinningWhileAnEdgeOpenIsWaitingNeverSlidesItAway()
    {
        auto s = make(0, 20);
        s->setLeaveMs(30);
        s->edgeEntered();
        QTRY_VERIFY_WITH_TIMEOUT(s->isOpen(), 1000);
        s->edgeLeft();
        s->setPinned(true);
        QTest::qWait(120); // past the leave time
        QVERIFY(s->isOpen());
    }
};

QTEST_GUILESS_MAIN(SidebarTest)
#include "tst_sidebar.moc"
