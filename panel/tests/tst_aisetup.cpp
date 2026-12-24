// SPDX-License-Identifier: GPL-2.0-or-later
// N-515h: the card in the empty Chat area when the AI is not set up: which state the panel is in (Claude Code missing, signed out, ready), what the
// card says for it, and that its button opens the same setup window as the banner. A fake `claude` and a fake opener stand in for the real ones.
#include "AiSetup.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class AiSetupTest : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir dir;

    QString script(const QString &name, const QString &body)
    {
        const QString path = dir.filePath(name);
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(("#!/bin/sh\n" + body + "\n").toUtf8());
        f.close();
        f.setPermissions(QFile::permissions(path) | QFile::ExeUser);
        return path;
    }

    // `claude auth status --json`: the JSON the test sets in the file `auth.json`, exit 1 when not logged in (as the real one does)
    QString fakeClaude()
    {
        return script("claude",
                      "cat \"" + dir.filePath("auth.json") + "\"\n"
                      "case \"$(cat \"" + dir.filePath("auth.json") + "\")\" in *'\"loggedIn\": true'*|*'\"loggedIn\":true'*) exit 0;; esac\nexit 1");
    }

    void auth(const QString &json)
    {
        QFile f(dir.filePath("auth.json"));
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.write(json.toUtf8());
    }

    std::unique_ptr<AiSetup> make(bool installed = true)
    {
        qputenv("NISSE_CLAUDE", installed ? fakeClaude().toLocal8Bit() : dir.filePath("no-such-claude").toLocal8Bit());
        qputenv("NISSE_WELCOME", script("opener", "echo \"$@\" >> \"" + dir.filePath("opened") + "\"").toLocal8Bit());
        QFile::remove(dir.filePath("opened"));
        return std::make_unique<AiSetup>();
    }

    static void settle(AiSetup &s)
    {
        for (int i = 0; i < 200 && s.state() == QStringLiteral("checking"); ++i)
            QTest::qWait(25);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        qputenv("NISSE_PROVIDER_FILE", dir.filePath("no-pick-yet").toLocal8Bit()); // nothing picked: Claude
    }

    void claudeNotInstalledAsksToSetItUp()
    {
        auto s = make(false);
        s->setBackend(QStringLiteral("max"));
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("missing"));
        QVERIFY(s->cardVisible());
        QCOMPARE(s->headline(), QStringLiteral("Set Up Claude Code"));
        QCOMPARE(s->button(), QStringLiteral("Set Up Claude Code"));
        QCOMPARE(s->sentence(), QStringLiteral("Claude Code is not installed yet. Set it up to start chatting."));
    }

    void whatTheDaemonSaysAboutTheInstallReplacesTheGeneralSentence()
    {
        auto s = make(false);
        s->setBackend(QStringLiteral("max"));
        s->setInstallSentence(QStringLiteral("Claude Code is not installed yet: waiting for a network connection. nisse tries again every 2 minutes."));
        s->refresh();
        settle(*s);
        QVERIFY(s->sentence().contains(QStringLiteral("waiting for a network connection")));
        QCOMPARE(s->headline(), QStringLiteral("Set Up Claude Code"));
    }

    void signedOutOnTheSubscriptionBackendAsksToSignIn()
    {
        auto s = make();
        auth(R"({"loggedIn": false, "authMethod": "none"})");
        s->setBackend(QStringLiteral("max"));
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("signed-out"));
        QVERIFY(s->cardVisible());
        QCOMPARE(s->headline(), QStringLiteral("Sign In to Claude Code"));
        QCOMPARE(s->button(), QStringLiteral("Sign In"));
        QCOMPARE(s->sentence(), QStringLiteral("Sign in with your Claude account to start chatting."));
    }

    void signedOutDoesNotMatterForAThirdPartyBackend()
    {
        // a local model needs Claude Code installed but no Claude account
        auto s = make();
        auth(R"({"loggedIn": false})");
        s->setBackend(QStringLiteral("ollama @ localhost"));
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("signed-out"));
        QVERIFY(!s->cardVisible());
    }

    void signedOutWithTheBackendNotKnownYetIsNotNagged()
    {
        auto s = make();
        auth(R"({"loggedIn": false})");
        s->setBackend(QStringLiteral("daemon offline"));
        s->refresh();
        settle(*s);
        QVERIFY(!s->cardVisible());
    }

    void signedInShowsNoCard()
    {
        auto s = make();
        auth(R"({"loggedIn": true, "authMethod": "claudeai"})");
        s->setBackend(QStringLiteral("max"));
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("ready"));
        QVERIFY(!s->cardVisible());
    }

    void anUnreadableStatusIsNotNagged()
    {
        auto s = make();
        auth(QStringLiteral("this is not json"));
        s->setBackend(QStringLiteral("max"));
        s->refresh();
        settle(*s);
        QVERIFY(!s->cardVisible());
    }

    void theButtonOpensTheSameSetupWindowAsTheBanner()
    {
        auto s = make(false);
        s->setBackend(QStringLiteral("max"));
        s->refresh();
        settle(*s);
        s->open();
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dir.filePath("opened")), 3000);
        QFile f(dir.filePath("opened"));
        f.open(QIODevice::ReadOnly);
        QCOMPARE(QString::fromUtf8(f.readAll()).trimmed(), QStringLiteral("--claude"));
    }

    void theCardGoesAwayByItselfOnceSignedIn()
    {
        auto s = make();
        auth(R"({"loggedIn": false})");
        s->setBackend(QStringLiteral("max"));
        s->setRecheckMs(60);
        s->refresh();
        settle(*s);
        QVERIFY(s->cardVisible());
        auth(R"({"loggedIn": true})"); // signed in through the setup window
        QTRY_VERIFY_WITH_TIMEOUT(!s->cardVisible(), 3000);
        QCOMPARE(s->state(), QStringLiteral("ready"));
    }

    void closingTheSetupWindowChecksAgainAtOnce()
    {
        auto s = make();
        auth(R"({"loggedIn": false})");
        s->setBackend(QStringLiteral("max"));
        s->refresh();
        settle(*s);
        QVERIFY(s->cardVisible());
        auth(R"({"loggedIn": true})");
        s->open(); // the fake opener ends at once, as a closed window does
        QTRY_VERIFY_WITH_TIMEOUT(!s->cardVisible(), 3000);
    }

    void aChangeOfBackendOrInstallSentenceUpdatesTheCardWithoutAnotherCheck()
    {
        auto s = make();
        auth(R"({"loggedIn": false})");
        s->setBackend(QStringLiteral("ollama @ localhost"));
        s->refresh();
        settle(*s);
        QVERIFY(!s->cardVisible());
        QSignalSpy changed(s.get(), &AiSetup::changed);
        s->setBackend(QStringLiteral("max"));
        QVERIFY(s->cardVisible());
        QVERIFY(changed.count() >= 1);
    }

private:
    // N-921g: the provider picked at setup. Anything but Claude is checked by its program and the sign-in mark nisse's setup window leaves, not by `claude`.
    void pick(const QString &name)
    {
        QFile f(dir.filePath("provider"));
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.write((name + "\n").toUtf8());
        qputenv("NISSE_PROVIDER_FILE", dir.filePath("provider").toLocal8Bit());
        qputenv("XDG_STATE_HOME", dir.filePath("state").toLocal8Bit());
        QDir().mkpath(dir.filePath("state/nisse"));
        QFile::remove(dir.filePath("state/nisse/codex-signed-in"));
    }
    void withProgram(bool there)
    {
        const QString path = dir.filePath("codex-program");
        QFile::remove(path);
        if (there)
            script("codex-program", "exit 0");
        qputenv("NISSE_PROVIDER_BIN", path.toLocal8Bit());
    }

private slots:
    void anotherProviderNotInstalledAsksToSetUpTheAiNotClaude()
    {
        pick(QStringLiteral("openai"));
        withProgram(false);
        auto s = make();
        s->setBackend(QStringLiteral("openai"));
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("missing"));
        QVERIFY(s->cardVisible());
        QCOMPARE(s->headline(), QStringLiteral("Set Up Your AI"));
        QCOMPARE(s->button(), QStringLiteral("Set Up Your AI"));
        QVERIFY(!s->sentence().contains(QStringLiteral("Claude")));
        QVERIFY(s->sentence().contains(QStringLiteral("OpenAI")));
    }

    void anotherProviderInstalledButNotSignedInAsksToSignIn()
    {
        pick(QStringLiteral("openai"));
        withProgram(true);
        auto s = make();
        s->setBackend(QStringLiteral("openai"));
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("signed-out"));
        QVERIFY(s->cardVisible());
        QCOMPARE(s->headline(), QStringLiteral("Sign In to OpenAI"));
        QCOMPARE(s->button(), QStringLiteral("Sign In"));
    }

    void anotherProviderSignedInShowsNoCard()
    {
        pick(QStringLiteral("openai"));
        withProgram(true);
        QFile mark(dir.filePath("state/nisse/codex-signed-in"));
        QVERIFY(mark.open(QIODevice::WriteOnly));
        auto s = make();
        s->setBackend(QStringLiteral("openai"));
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("ready"));
        QVERIFY(!s->cardVisible());
    }

    void theLocalModelNeverShowsTheCard()
    {
        pick(QStringLiteral("local"));
        withProgram(false);
        auto s = make();
        s->setBackend(QStringLiteral("local"));
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("ready"));
        QVERIFY(!s->cardVisible());
    }

    // Other API Key asks for the address, the model and the key in the setup window until the key is saved (a follow-up of N-921g)
    void otherApiKeyWithoutASavedKeyAsksToAddIt()
    {
        QFile::remove(dir.filePath("state/nisse/api-key-saved"));
        pick(QStringLiteral("api"));
        withProgram(false);
        auto s = make();
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("needs-key"));
        QVERIFY(s->cardVisible());
        QCOMPARE(s->headline(), QStringLiteral("Add Your Key"));
        QCOMPARE(s->sentence(), QStringLiteral("Add your key to start chatting."));
        QCOMPARE(s->button(), QStringLiteral("Add Your Key"));
        s->open();
        QTRY_VERIFY(QFile::exists(dir.filePath("opened")));
    }

    void otherApiKeyWithTheKeySavedShowsNoCard()
    {
        pick(QStringLiteral("api"));
        withProgram(false);
        QFile mark(dir.filePath("state/nisse/api-key-saved"));
        QVERIFY(mark.open(QIODevice::WriteOnly));
        mark.close();
        auto s = make();
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("ready"));
        QVERIFY(!s->cardVisible());
        QFile::remove(dir.filePath("state/nisse/api-key-saved"));
    }

    void theButtonOpensTheSameWindowForAnotherProvider()
    {
        pick(QStringLiteral("xai"));
        withProgram(false);
        auto s = make();
        s->setBackend(QStringLiteral("xai"));
        s->refresh();
        settle(*s);
        s->open();
        QTRY_VERIFY(QFile::exists(dir.filePath("opened")));
    }

    void thePersonsOwnPickBeatsWhatSetupRecorded()
    {
        pick(QStringLiteral("claude"));   // setup recorded Claude for the whole system
        withProgram(false);
        QDir().mkpath(dir.filePath("config/nisse"));
        QFile mine(dir.filePath("config/nisse/provider"));
        QVERIFY(mine.open(QIODevice::WriteOnly | QIODevice::Truncate));
        mine.write("xai\n");
        mine.close();
        qputenv("XDG_CONFIG_HOME", dir.filePath("config").toLocal8Bit());
        auto s = make();
        s->setBackend(QStringLiteral("xai"));
        s->refresh();
        settle(*s);
        QCOMPARE(s->state(), QStringLiteral("missing"));
        QCOMPARE(s->headline(), QStringLiteral("Set Up Your AI"));
        QVERIFY(s->sentence().contains(QStringLiteral("xAI Grok Build")));
        QFile::remove(dir.filePath("config/nisse/provider"));
    }

    void afterwardsClaudeIsTheDefaultAgain()
    {
        qputenv("NISSE_PROVIDER_FILE", dir.filePath("no-pick-yet").toLocal8Bit());
        qunsetenv("NISSE_PROVIDER_BIN");
    }
};

QTEST_GUILESS_MAIN(AiSetupTest)
#include "tst_aisetup.moc"
