// SPDX-License-Identifier: GPL-2.0-or-later
// The Claude Code setup logic (N-515c, docs/claude-code-setup.md): every state of the window, driven against stand-ins for nisse-fetch-claude
// and claude. No window, no network.
#include "ClaudeSetup.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class ClaudeSetupTest : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
    QString fixtures() const { return QStringLiteral(FIXTURE_DIR); }
    QString claudePath() const { return dir.filePath(QStringLiteral("installed-claude")); }

    void installFakeClaude() const
    {
        QFile::remove(claudePath());
        QVERIFY(QFile::copy(fixtures() + QStringLiteral("/fake-claude"), claudePath()));
        QFile(claudePath()).setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    void touch(const QString &name)
    {
        QFile f(dir.filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
    }
    void untouch(const QString &name) const { QFile::remove(dir.filePath(name)); }
    QString read(const QString &name) const
    {
        QFile f(dir.filePath(name));
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(dir.isValid());
        for (const char *n : {"loggedin", "status-broken", "login-cannot-start", "old-wording", "login-dies", "claude-calls", "fetch-calls"})
            untouch(QString::fromLatin1(n));
        QFile::remove(claudePath());
        qputenv("FAKE_DIR", dir.path().toUtf8());
        qputenv("FAKE_FETCH", "ok");
        qputenv("FAKE_CLAUDE_SOURCE", (fixtures() + QStringLiteral("/fake-claude")).toUtf8());
        qputenv("NISSE_CLAUDE", claudePath().toUtf8());
        qputenv("NISSE_FETCH_CLAUDE", (fixtures() + QStringLiteral("/fake-fetch")).toUtf8());
    }

    void missingWhenThereIsNoClaude()
    {
        ClaudeSetup s;
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("missing"));
        QCOMPARE(s.step(), 1);
    }

    void signedOutWhenClaudeAnswersNotLoggedIn()
    {
        installFakeClaude();
        ClaudeSetup s;
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("signed-out"));
        QCOMPARE(s.step(), 2);
    }

    void signedInShowsTheAccount()
    {
        installFakeClaude();
        touch(QStringLiteral("loggedin"));
        ClaudeSetup s;
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("signed-in"));
        QCOMPARE(s.step(), 3);
        QCOMPARE(s.account(), QStringLiteral("person@example.test"));
    }

    void anUnreadableAnswerIsAFailureWithAPlainSentence()
    {
        installFakeClaude();
        touch(QStringLiteral("status-broken"));
        ClaudeSetup s;
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("failed"));
        QVERIFY(s.message().endsWith(QLatin1Char('.')));
    }

    void installGoesThroughTheStagesAndThenAsksForSignIn()
    {
        ClaudeSetup s;
        QStringList stages;
        QObject::connect(&s, &ClaudeSetup::stageChanged, [&] { stages << s.stage(); });
        s.install();
        QCOMPARE(s.state(), QStringLiteral("installing"));
        QTRY_COMPARE_WITH_TIMEOUT(s.state(), QStringLiteral("signed-out"), 10000);
        // the installer gives stage lines and no numbers, so the window shows stages (docs/claude-code-setup.md)
        QVERIFY2(stages.contains(QStringLiteral("checking")) && stages.contains(QStringLiteral("downloading")) && stages.contains(QStringLiteral("finishing")),
                 qPrintable(stages.join(QLatin1Char(','))));
        QCOMPARE(s.stage(), QString());
    }

    void noNetworkIsItsOwnState()
    {
        qputenv("FAKE_FETCH", "offline");
        ClaudeSetup s;
        s.install();
        QTRY_COMPARE(s.state(), QStringLiteral("no-network"));
        QVERIFY(s.message().contains(QStringLiteral("network")));
        QVERIFY(s.message().endsWith(QLatin1Char('.')));
    }

    void tooLittleRoomIsItsOwnStateAndSaysTheRoomNeeded()
    {
        // N-515d: nisse-fetch-claude checks the room before downloading and says it in its last line
        qputenv("FAKE_FETCH", "noroom");
        ClaudeSetup s;
        s.install();
        QTRY_COMPARE(s.state(), QStringLiteral("no-room"));
        QCOMPARE(s.message(), QStringLiteral("Claude Code needs about 900 MB of free space, and only 310 MB is free."));
        QCOMPARE(s.step(), 1);
        QVERIFY(!s.busy());
    }

    void aFailedInstallSaysSoAndKeepsTheInstallersLastWords()
    {
        qputenv("FAKE_FETCH", "fail");
        ClaudeSetup s;
        s.install();
        QTRY_COMPARE(s.state(), QStringLiteral("failed"));
        QVERIFY(s.message().endsWith(QLatin1Char('.')));
        QVERIFY2(s.detail().contains(QStringLiteral("download failed")), qPrintable(s.detail()));
    }

    void signInPrintsTheLinkAndWaitsForTheCode()
    {
        installFakeClaude();
        ClaudeSetup s;
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("signing-in"));
        QCOMPARE(s.signInUrl(), QStringLiteral("https://example.test/oauth/authorize?code=true&state=abc123"));
        // the CLI opens the browser itself (BROWSER), so the window does not open a second tab: it shows the link as a fallback
    }

    void aWrongCodeIsSaidSoAndTheCodeCanBeTriedAgain()
    {
        installFakeClaude();
        ClaudeSetup s;
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("signing-in"));
        s.submitCode(QStringLiteral("nope"));
        QTRY_COMPARE(s.state(), QStringLiteral("wrong-code"));
        QVERIFY(s.message().endsWith(QLatin1Char('.')));
        s.submitCode(QStringLiteral("nope again"));
        QTRY_COMPARE_WITH_TIMEOUT(s.state(), QStringLiteral("wrong-code"), 5000);
        s.submitCode(QStringLiteral("  goodcode \n"));
        QTRY_COMPARE_WITH_TIMEOUT(s.state(), QStringLiteral("signed-in"), 10000);
        QCOMPARE(s.account(), QStringLiteral("person@example.test"));
    }

    void theEarlierWordingOfAWrongCodeIsStillUnderstood()
    {
        installFakeClaude();
        touch(QStringLiteral("old-wording"));
        ClaudeSetup s;
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("signing-in"));
        s.submitCode(QStringLiteral("nope"));
        QTRY_COMPARE(s.state(), QStringLiteral("wrong-code"));
    }

    void aRefusedCodeEndsTheSignInAndSaysSo()
    {
        // N-515f, hand test 2026-12-07: the CLI ends the login when the service refuses a whole code, and the window went back
        // to "not signed in" without a word
        installFakeClaude();
        ClaudeSetup s;
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("signing-in"));
        s.submitCode(QStringLiteral("bad#code"));
        QTRY_COMPARE_WITH_TIMEOUT(s.state(), QStringLiteral("signed-out"), 5000);
        QCOMPARE(s.message(), QStringLiteral("That code was not accepted. Press Sign In to get a new code."));
        QVERIFY(s.signInUrl().isEmpty());
        QCOMPARE(s.step(), 2);
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("signing-in"));
        QVERIFY(s.message().isEmpty());
        s.submitCode(QStringLiteral("good#code"));
        QTRY_COMPARE_WITH_TIMEOUT(s.state(), QStringLiteral("signed-in"), 10000);
    }

    void aSignInThatEndsUnexpectedlyIsAFailureWithTheLastWords()
    {
        installFakeClaude();
        touch(QStringLiteral("login-dies"));
        ClaudeSetup s;
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("signing-in"));
        s.submitCode(QStringLiteral("whatever"));
        QTRY_COMPARE_WITH_TIMEOUT(s.state(), QStringLiteral("failed"), 5000);
        QCOMPARE(s.message(), QStringLiteral("The sign-in did not finish."));
        QVERIFY2(s.detail().contains(QStringLiteral("something unexpected happened")), qPrintable(s.detail()));
    }

    void anEmptyCodeIsIgnored()
    {
        installFakeClaude();
        ClaudeSetup s;
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("signing-in"));
        s.submitCode(QStringLiteral("   "));
        QTest::qWait(300);
        QCOMPARE(s.state(), QStringLiteral("signing-in"));
    }

    void cancellingASignInGoesBackToSignedOut()
    {
        installFakeClaude();
        ClaudeSetup s;
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("signing-in"));
        s.cancelSignIn();
        QTRY_COMPARE_WITH_TIMEOUT(s.state(), QStringLiteral("signed-out"), 5000);
        QVERIFY(s.signInUrl().isEmpty());
    }

    void aSignInThatCannotStartIsAFailure()
    {
        installFakeClaude();
        touch(QStringLiteral("login-cannot-start"));
        ClaudeSetup s;
        s.startSignIn();
        QTRY_COMPARE_WITH_TIMEOUT(s.state(), QStringLiteral("failed"), 5000);
        QVERIFY(s.message().endsWith(QLatin1Char('.')));
    }

    void signOutReturnsToSignedOut()
    {
        installFakeClaude();
        touch(QStringLiteral("loggedin"));
        ClaudeSetup s;
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("signed-in"));
        s.signOut();
        QTRY_COMPARE_WITH_TIMEOUT(s.state(), QStringLiteral("signed-out"), 5000);
        QVERIFY(read(QStringLiteral("claude-calls")).contains(QStringLiteral("auth logout")));
        QVERIFY(s.account().isEmpty());
    }

    void signingInWhileClaudeIsMissingAsksToInstallFirst()
    {
        ClaudeSetup s;
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("missing"));
    }
};

QTEST_MAIN(ClaudeSetupTest)
#include "tst_claudesetup.moc"
