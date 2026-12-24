// SPDX-License-Identifier: GPL-2.0-or-later
// The panel's sentence about the first-boot fetch of Claude Code, for each state the daemon reports (GetSetupStatus).
#include "SetupText.h"

#include <QTest>

class SetupTextTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void installedOrNotStartedSaysNothing()
    {
        QCOMPARE(setupSentence(QStringLiteral("installed")), QString());
        QCOMPARE(setupSentence(QStringLiteral("not-started")), QString());
        QCOMPARE(setupSentence(QStringLiteral("unknown")), QString());
    }

    void waitingForTheNetworkSaysSo()
    {
        QVERIFY(setupSentence(QStringLiteral("waiting-for-network")).contains(QStringLiteral("waiting for a network connection")));
        QVERIFY(setupSentence(QStringLiteral("waiting-for-network")).contains(QStringLiteral("local model")));
    }

    void aFailureSaysSo()
    {
        QVERIFY(setupSentence(QStringLiteral("failed")).startsWith(QStringLiteral("Claude Code could not be installed yet.")));
    }

    void tooLittleRoomSaysSoInPlainWords()
    {
        // N-515d: nisse-fetch-claude found too little free space before downloading
        const QString s = setupSentence(QStringLiteral("no-room"));
        QVERIFY2(s.contains(QStringLiteral("not enough free space")), qPrintable(s));
        QVERIFY(s.endsWith(QLatin1Char('.')));
    }

    // N-927g: what Windows programs are waiting for
    void windowsProgramsPreparingSaysSoInPlainWords()
    {
        const QString s = windowsSentence(QStringLiteral("preparing"));
        QVERIFY2(s.contains(QStringLiteral("first Windows program")), qPrintable(s));
        QVERIFY(s.endsWith(QLatin1Char('.')));
    }

    void windowsProgramsBeingFixedSaysSo()
    {
        const QString s = windowsSentence(QStringLiteral("fixing"));
        QVERIFY2(s.contains(QStringLiteral("needs something added")), qPrintable(s));
        QVERIFY(s.endsWith(QLatin1Char('.')));
    }

    void nothingToSayWhenWindowsProgramsAreNotWaiting()
    {
        QCOMPARE(windowsSentence(QString()), QString());
        QCOMPARE(windowsSentence(QStringLiteral("something new")), QString());
    }

    void theClaudeSentenceComesFirstAndWindowsFillsTheGap()
    {
        QCOMPARE(setupLine(QStringLiteral("installed"), QStringLiteral("fixing")), windowsSentence(QStringLiteral("fixing")));
        QCOMPARE(setupLine(QStringLiteral("failed"), QStringLiteral("fixing")), setupSentence(QStringLiteral("failed")));
        QCOMPARE(setupLine(QStringLiteral("installed"), QString()), QString());
    }
};

QTEST_GUILESS_MAIN(SetupTextTest)
#include "tst_setuptext.moc"
