// SPDX-License-Identifier: GPL-2.0-or-later
// The "Set Up Your AI" logic for every provider but Claude (N-921g): which provider was picked at setup, whether its program is there, the install through
// nisse-fetch-provider and the sign-in in a terminal window. Driven against stand-ins; no window, no network.
#include "ProviderSetup.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class ProviderSetupTest : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
    QString fixtures() const { return QStringLiteral(FIXTURE_DIR); }
    QString binPath() const { return dir.filePath(QStringLiteral("installed-provider")); }
    void pick(const QString &name)
    {
        QFile f(dir.filePath(QStringLiteral("provider")));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write((name + QLatin1Char('\n')).toUtf8());
    }
    void installProgram()
    {
        QFile f(binPath());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\n");
        f.close();
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    QString read(const QString &name) const
    {
        QFile f(dir.filePath(name));
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(dir.isValid());
        for (const char *n : {"provider", "provider-fetch-calls", "terminal-calls", "secrets-calls", "secrets-stdin", "state/nisse/api-key-saved", "state/nisse/codex-signed-in", "state/nisse/grok-signed-in", "state/nisse/agy-signed-in"})
            QFile::remove(dir.filePath(QString::fromLatin1(n)));
        QFile::remove(binPath());
        QDir(dir.path()).mkpath(QStringLiteral("state/nisse"));
        qputenv("FAKE_DIR", dir.path().toUtf8());
        qputenv("FAKE_FETCH", "ok");
        qunsetenv("FAKE_TERMINAL_EXIT");
        qputenv("NISSE_PROVIDER_FILE", dir.filePath(QStringLiteral("provider")).toUtf8());
        qputenv("NISSE_PROVIDER_BIN", binPath().toUtf8());
        qputenv("NISSE_FETCH_PROVIDER", (fixtures() + QStringLiteral("/fake-provider-fetch")).toUtf8());
        qputenv("NISSE_TERMINAL", (fixtures() + QStringLiteral("/fake-terminal")).toUtf8());
        qputenv("NISSE_SECRETS_BIN", (fixtures() + QStringLiteral("/fake-secrets")).toUtf8());
        qputenv("XDG_STATE_HOME", dir.filePath(QStringLiteral("state")).toUtf8());
        // the person's own pick and backends file, and the templates it is made from
        QDir(dir.filePath(QStringLiteral("config"))).removeRecursively();
        QDir(dir.filePath(QStringLiteral("templates"))).removeRecursively();
        QDir(dir.path()).mkpath(QStringLiteral("state/nisse"));
        QDir(dir.path()).mkpath(QStringLiteral("config/nisse"));
        QDir(dir.path()).mkpath(QStringLiteral("templates"));
        for (const char *n : {"claude", "openai", "xai"}) {
            QFile t(dir.filePath(QStringLiteral("templates/%1.toml").arg(QLatin1String(n))));
            QVERIFY(t.open(QIODevice::WriteOnly));
            t.write(QByteArray("# nisse-provider-template\nmain = \"") + n + "\"\n");
        }
        qputenv("XDG_CONFIG_HOME", dir.filePath(QStringLiteral("config")).toUtf8());
        qputenv("NISSE_PROVIDER_TEMPLATES", dir.filePath(QStringLiteral("templates")).toUtf8());
    }

    void theChosenProviderIsReadFromSetupsFileAndDefaultsToClaude()
    {
        QCOMPARE(ProviderSetup::chosen(), QStringLiteral("claude"));
        for (const char *n : {"openai", "google", "xai", "api", "local", "claude"}) {
            pick(QString::fromLatin1(n));
            QCOMPARE(ProviderSetup::chosen(), QString::fromLatin1(n));
        }
        pick(QStringLiteral("nonsense; rm"));
        QCOMPARE(ProviderSetup::chosen(), QStringLiteral("claude"));
    }

    void theTitlesAreTheVendorsNames()
    {
        pick(QStringLiteral("openai"));
        QCOMPARE(ProviderSetup().title(), QStringLiteral("OpenAI"));
        pick(QStringLiteral("xai"));
        QCOMPARE(ProviderSetup().title(), QStringLiteral("xAI Grok Build"));
        pick(QStringLiteral("google"));
        QCOMPARE(ProviderSetup().title(), QStringLiteral("Google"));
    }

    void missingWhenTheProgramIsNotThere()
    {
        pick(QStringLiteral("openai"));
        ProviderSetup s;
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("missing"));
        QCOMPARE(s.step(), 1);
    }

    void installAsksTheFetchForThePickedProviderAndThenWantsASignIn()
    {
        pick(QStringLiteral("openai"));
        ProviderSetup s;
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("missing"));
        s.install();
        QCOMPARE(s.state(), QStringLiteral("installing"));
        QTRY_COMPARE(s.state(), QStringLiteral("signed-out"));
        QCOMPARE(read(QStringLiteral("provider-fetch-calls")).trimmed(), QStringLiteral("codex"));
        QCOMPARE(s.step(), 2);
    }

    void grokIsFetchedUnderItsOwnName()
    {
        pick(QStringLiteral("xai"));
        ProviderSetup s;
        s.refresh();
        s.install();
        QTRY_COMPARE(s.state(), QStringLiteral("signed-out"));
        QCOMPARE(read(QStringLiteral("provider-fetch-calls")).trimmed(), QStringLiteral("grok"));
    }

    void theInstallersAnswersBecomePlainStates()
    {
        pick(QStringLiteral("openai"));
        for (const auto &c : {std::pair<const char *, const char *>{"offline", "no-network"}, {"noroom", "no-room"}, {"fail", "failed"}}) {
            qputenv("FAKE_FETCH", c.first);
            ProviderSetup s;
            s.refresh();
            s.install();
            QTRY_COMPARE(s.state(), QString::fromLatin1(c.second));
            QVERIFY2(s.message().endsWith(QLatin1Char('.')), c.first);
        }
        qputenv("FAKE_FETCH", "noroom");
        ProviderSetup s;
        s.install();
        QTRY_COMPARE(s.state(), QStringLiteral("no-room"));
        QVERIFY(s.message().contains(QStringLiteral("310 MB")));
    }

    void signingInOpensATerminalWithTheProvidersLoginAndRemembersASuccess()
    {
        pick(QStringLiteral("openai"));
        installProgram();
        ProviderSetup s;
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("signed-out"));
        s.startSignIn();
        QCOMPARE(s.state(), QStringLiteral("signing-in"));
        QTRY_COMPARE(s.state(), QStringLiteral("signed-in"));
        QCOMPARE(read(QStringLiteral("terminal-calls")).trimmed(), QStringLiteral("-e %1 login --device-auth").arg(binPath()));
        QCOMPARE(s.step(), 3);
        // a later look finds it signed in without asking again
        ProviderSetup again;
        again.refresh();
        QTRY_COMPARE(again.state(), QStringLiteral("signed-in"));
    }

    void aSignInThatDidNotFinishSaysSoAndLeavesNothingRemembered()
    {
        pick(QStringLiteral("xai"));
        installProgram();
        qputenv("FAKE_TERMINAL_EXIT", "1");
        ProviderSetup s;
        s.refresh();
        s.startSignIn();
        QTRY_COMPARE(s.state(), QStringLiteral("signed-out"));
        QVERIFY(s.message().endsWith(QLatin1Char('.')));
        QVERIFY(!s.message().isEmpty());
        ProviderSetup again;
        again.refresh();
        QTRY_COMPARE(again.state(), QStringLiteral("signed-out"));
    }

    void googleCannotBeInstalledYetAndSaysSo()
    {
        pick(QStringLiteral("google"));
        ProviderSetup s;
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("manual"));
        QVERIFY(s.message().endsWith(QLatin1Char('.')));
        s.install();
        QCOMPARE(read(QStringLiteral("provider-fetch-calls")), QString());
        // once the program is there, the sign-in is the terminal's own
        installProgram();
        s.refresh();
        QTRY_COMPARE(s.state(), QStringLiteral("signed-out"));
    }

    void theLocalModelNeedsNothingHere()
    {
        pick(QStringLiteral("local"));
        ProviderSetup l;
        l.refresh();
        QTRY_COMPARE(l.state(), QStringLiteral("elsewhere"));
        QVERIFY(!l.message().isEmpty());
    }

    // Other API Key (N-921g follow-up): the address, the model and the key are asked for here; the key goes to the wallet and nowhere else.
    void otherApiKeyAsksForTheKeyUntilItIsSaved()
    {
        pick(QStringLiteral("api"));
        ProviderSetup a;
        a.refresh();
        QTRY_COMPARE(a.state(), QStringLiteral("needs-key"));
        QCOMPARE(a.step(), 2);
    }

    void savingTheKeyWritesTheBackendTheWalletEntryAndRemembersIt()
    {
        pick(QStringLiteral("api"));
        ProviderSetup a;
        a.refresh();
        QCOMPARE(a.saveKey(QStringLiteral("https://api.deepseek.com/anthropic"), QStringLiteral("deepseek-chat"), QStringLiteral("sk-abc123")), QString());
        QCOMPARE(a.state(), QStringLiteral("key-saved"));
        QCOMPARE(a.step(), 3);
        const QString toml = read(QStringLiteral("config/nisse/backends.toml"));
        for (const char *want : {"# nisse-provider-template", "main = \"other\"", "offline = \"local\"", "name = \"other\"", "kind = \"api\"", "base_url = \"https://api.deepseek.com/anthropic\"",
                                 "model = \"deepseek-chat\"", "vision = \"local\"", "name = \"local\""})
            QVERIFY2(toml.contains(QString::fromLatin1(want)), want);
        QVERIFY2(!toml.contains(QStringLiteral("sk-abc123")), "the key is in the wallet, never in a config file");
        QCOMPARE(read(QStringLiteral("secrets-calls")).trimmed(), QStringLiteral("store api-key-other"));
        QCOMPARE(read(QStringLiteral("secrets-stdin")), QStringLiteral("sk-abc123"));
        // a later window knows
        ProviderSetup again;
        again.refresh();
        QTRY_COMPARE(again.state(), QStringLiteral("key-saved"));
    }

    void anOpenAiStyleProviderIsMarkedInTheFileAndAnotherIsNot()
    {
        pick(QStringLiteral("api"));
        for (const bool style : {true, false}) {
            ProviderSetup a;
            QCOMPARE(a.saveKey(QStringLiteral("https://api.example.com/v1"), QStringLiteral("m"), QStringLiteral("k"), style), QString());
            const QString toml = read(QStringLiteral("config/nisse/backends.toml"));
            QCOMPARE(toml.contains(QStringLiteral("model = \"m\"\nstyle = \"openai\"\n\n[[backends]]")), style);
        }
    }

    void anAddressOrModelThatCouldBreakTheFileOrAnEmptyKeyIsRefusedInWords()
    {
        pick(QStringLiteral("api"));
        ProviderSetup a;
        a.refresh();
        const QString good = QStringLiteral("https://api.example.com/anthropic");
        QVERIFY(!a.saveKey(QStringLiteral("api.example.com"), QStringLiteral("m"), QStringLiteral("k")).isEmpty());
        QVERIFY(!a.saveKey(QStringLiteral("https://x.com/a b"), QStringLiteral("m"), QStringLiteral("k")).isEmpty());
        QVERIFY(!a.saveKey(QStringLiteral("https://x.com/\"\nmain = \"x"), QStringLiteral("m"), QStringLiteral("k")).isEmpty());
        QVERIFY(!a.saveKey(good, QString(), QStringLiteral("k")).isEmpty());
        QVERIFY(!a.saveKey(good, QStringLiteral("m\"\n[[backends]]"), QStringLiteral("k")).isEmpty());
        QVERIFY(!a.saveKey(good, QStringLiteral("m"), QString()).isEmpty());
        QVERIFY(!a.saveKey(good, QStringLiteral("m"), QStringLiteral("k\nx")).isEmpty());
        QVERIFY2(!QFile::exists(dir.filePath(QStringLiteral("config/nisse/backends.toml"))), "nothing is written when anything is refused");
        QCOMPARE(read(QStringLiteral("secrets-calls")), QString());
        QCOMPARE(a.state(), QStringLiteral("needs-key"));
    }

    void aWalletThatRefusesTheKeyLeavesNoBackendBehind()
    {
        pick(QStringLiteral("api"));
        qputenv("FAKE_SECRETS_FAIL", "The wallet is locked.");
        ProviderSetup a;
        a.refresh();
        const QString said = a.saveKey(QStringLiteral("https://api.example.com/anthropic"), QStringLiteral("m"), QStringLiteral("k"));
        qunsetenv("FAKE_SECRETS_FAIL");
        QCOMPARE(said, QStringLiteral("The wallet is locked."));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("config/nisse/backends.toml"))));
        QCOMPARE(a.state(), QStringLiteral("needs-key"));
    }

    void aBackendsFileThePersonWroteIsNotReplacedByTheKeyWindow()
    {
        pick(QStringLiteral("api"));
        QFile mine(dir.filePath(QStringLiteral("config/nisse/backends.toml")));
        QVERIFY(mine.open(QIODevice::WriteOnly));
        mine.write("main = \"max\"\n");
        mine.close();
        ProviderSetup a;
        a.refresh();
        QVERIFY(!a.saveKey(QStringLiteral("https://api.example.com/anthropic"), QStringLiteral("m"), QStringLiteral("k")).isEmpty());
        QCOMPARE(read(QStringLiteral("config/nisse/backends.toml")), QStringLiteral("main = \"max\"\n"));
        QCOMPARE(read(QStringLiteral("secrets-calls")), QString());
    }

    // The picker (the live session has no setup page): the person's own pick, written without a password, and the backends file made from the template.
    void chooseWritesThePersonsOwnPickAndBackends()
    {
        pick(QStringLiteral("claude"));   // what setup recorded for the whole system
        ProviderSetup s;
        QCOMPARE(s.provider(), QStringLiteral("claude"));
        QSignalSpy changed(&s, &ProviderSetup::providerChanged);
        QCOMPARE(s.choose(QStringLiteral("openai")), QString());
        QCOMPARE(s.provider(), QStringLiteral("openai"));
        QCOMPARE(s.title(), QStringLiteral("OpenAI"));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(read(QStringLiteral("config/nisse/provider")).trimmed(), QStringLiteral("openai"));
        QVERIFY(read(QStringLiteral("config/nisse/backends.toml")).contains(QStringLiteral("main = \"openai\"")));
        // the next window starts from it, over what setup recorded
        QCOMPARE(ProviderSetup::chosen(), QStringLiteral("openai"));
        QTRY_COMPARE(s.state(), QStringLiteral("missing"));
        // and a second pick replaces the first, because the file is still nisse's own
        QCOMPARE(s.choose(QStringLiteral("xai")), QString());
        QCOMPARE(ProviderSetup::chosen(), QStringLiteral("xai"));
        QVERIFY(read(QStringLiteral("config/nisse/backends.toml")).contains(QStringLiteral("main = \"xai\"")));
    }

    void chooseNeverReplacesABackendsFileThePersonWroteThemselves()
    {
        QFile mine(dir.filePath(QStringLiteral("config/nisse/backends.toml")));
        QVERIFY(mine.open(QIODevice::WriteOnly));
        mine.write("main = \"max\"\n# my own\n");
        mine.close();
        ProviderSetup s;
        const QString said = s.choose(QStringLiteral("openai"));
        QVERIFY(said.endsWith(QLatin1Char('.')));
        QVERIFY(said.contains(QStringLiteral("Settings")));
        QCOMPARE(s.provider(), QStringLiteral("claude"));
        QVERIFY(read(QStringLiteral("config/nisse/backends.toml")).contains(QStringLiteral("# my own")));
        QCOMPARE(read(QStringLiteral("config/nisse/provider")), QString());
    }

    void chooseRefusesWhatIsNotOnTheList()
    {
        ProviderSetup s;
        for (const char *bad : {"nonsense", "../etc", "", "openai;x"})
            QVERIFY2(!s.choose(QString::fromLatin1(bad)).isEmpty(), bad);
        QCOMPARE(read(QStringLiteral("config/nisse/provider")), QString());
        QCOMPARE(s.provider(), QStringLiteral("claude"));
    }

    void chooseSaysSoWhenThereIsNoTemplate()
    {
        ProviderSetup s;
        QFile::remove(dir.filePath(QStringLiteral("templates/openai.toml")));
        QVERIFY(!s.choose(QStringLiteral("openai")).isEmpty());
        QCOMPARE(read(QStringLiteral("config/nisse/provider")), QString());
    }
};

QTEST_MAIN(ProviderSetupTest)
#include "tst_providersetup.moc"
