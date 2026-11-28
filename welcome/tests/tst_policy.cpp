// SPDX-License-Identifier: GPL-2.0-or-later
// When the Claude Code setup window opens at login (N-515c).
#include "Policy.h"

#include <QTemporaryDir>
#include <QtTest>

class PolicyTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void liveMediaIsRecognisedByItsKernelWord()
    {
        QVERIFY(Policy::isLive(QStringLiteral("BOOT_IMAGE=/vmlinuz root=live:CDLABEL=nisse rd.live.image quiet")));
        QVERIFY(!Policy::isLive(QStringLiteral("BOOT_IMAGE=/vmlinuz root=UUID=1 ro rhgb quiet")));
        QVERIFY(!Policy::isLive(QStringLiteral("rd.live.imagefoo")));
        QVERIFY(!Policy::isLive(QString()));
    }

    void itOpensWhenClaudeIsMissingOrSignedOut()
    {
        QTemporaryDir d;
        const QString cmd = QStringLiteral("ro quiet");
        QVERIFY(Policy::openAtLogin(cmd, d.path(), QStringLiteral("missing")));
        QVERIFY(Policy::openAtLogin(cmd, d.path(), QStringLiteral("signed-out")));
        QVERIFY(!Policy::openAtLogin(cmd, d.path(), QStringLiteral("signed-in")));
        QVERIFY(!Policy::openAtLogin(cmd, d.path(), QStringLiteral("failed")));
        QVERIFY(!Policy::openAtLogin(cmd, d.path(), QStringLiteral("no-network")));
    }

    void itNeverOpensOnLiveMedia()
    {
        QTemporaryDir d;
        QVERIFY(!Policy::openAtLogin(QStringLiteral("rd.live.image"), d.path(), QStringLiteral("missing")));
    }

    void itOpensOnceAndAShownWindowIsNotShownAgain()
    {
        QTemporaryDir d;
        const QString dir = d.path() + QStringLiteral("/nisse");
        QVERIFY(!Policy::dismissed(dir));
        Policy::markDismissed(dir);
        QVERIFY(Policy::dismissed(dir));
        QVERIFY(!Policy::openAtLogin(QStringLiteral("ro"), dir, QStringLiteral("signed-out")));
    }

    void theStateFolderFollowsXdgStateHome()
    {
        qputenv("XDG_STATE_HOME", "/tmp/xdg-state-test");
        QCOMPARE(Policy::stateDir(), QStringLiteral("/tmp/xdg-state-test/nisse"));
        qunsetenv("XDG_STATE_HOME");
        QVERIFY(Policy::stateDir().endsWith(QStringLiteral("/.local/state/nisse")));
    }
};

QTEST_MAIN(PolicyTest)
#include "tst_policy.moc"
