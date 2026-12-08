// SPDX-License-Identifier: GPL-2.0-or-later
// When the Claude Code setup window opens at login (N-515c).
#include "Policy.h"

#include <QFile>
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
        // /proc/cmdline ends with a newline and the live word is often the last one: found on the first live run of the rebuilt ISO
        QVERIFY(Policy::isLive(QStringLiteral("BOOT_IMAGE=/vmlinuz quiet rd.live.image\n")));
        QVERIFY(Policy::isLive(QStringLiteral("quiet  rd.live.image \t quiet\n")));
    }

    void itOpensWhenClaudeIsMissingOrSignedOut()
    {
        QTemporaryDir d;
        Policy::markTourShown(d.path());
        const QString cmd = QStringLiteral("ro quiet");
        QVERIFY(Policy::openAtLogin(cmd, d.path(), QStringLiteral("missing")));
        QVERIFY(Policy::openAtLogin(cmd, d.path(), QStringLiteral("signed-out")));
        QVERIFY(!Policy::openAtLogin(cmd, d.path(), QStringLiteral("signed-in")));
        QVERIFY(!Policy::openAtLogin(cmd, d.path(), QStringLiteral("failed")));
        QVERIFY(!Policy::openAtLogin(cmd, d.path(), QStringLiteral("no-network")));
    }

    void theSetupWindowWaitsForTheWelcomeTourSoThereIsNeverTwoAtFirstLogin()
    {
        QTemporaryDir d;
        QVERIFY(!Policy::openAtLogin(QStringLiteral("ro"), d.path(), QStringLiteral("missing")));
        Policy::markTourShown(d.path());
        QVERIFY(Policy::openAtLogin(QStringLiteral("ro"), d.path(), QStringLiteral("missing")));
    }

    void theSetupWindowNeverOpensInTheBootTheTourWasShownIn()
    {
        // N-515g, hand test 2026-12-07: both autostarts start together; the tour wrote its marker first and the setup window,
        // deciding later, opened beside it. The marker now says which boot wrote it.
        QTemporaryDir d;
        const QString boot = QStringLiteral("2b0c-boot-one");
        Policy::markTourShown(d.path(), boot);
        QVERIFY(Policy::tourShown(d.path()));
        QVERIFY(!Policy::openAtLogin(QStringLiteral("ro"), d.path(), QStringLiteral("missing"), boot));
        QVERIFY(Policy::openAtLogin(QStringLiteral("ro"), d.path(), QStringLiteral("missing"), QStringLiteral("2b0c-boot-two")));
    }

    void theBootIdIsReadFromTheKernel()
    {
        const QString id = Policy::bootId();
        QFile f(QStringLiteral("/proc/sys/kernel/random/boot_id"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(id, QString::fromLatin1(f.readAll()).trimmed());
        QVERIFY(!id.isEmpty());
    }

    void theTourOpensOnceAndNeverOnLiveMedia()
    {
        QTemporaryDir d;
        QVERIFY(Policy::tourWanted(QStringLiteral("ro quiet"), d.path()));
        QVERIFY(!Policy::tourWanted(QStringLiteral("ro rd.live.image"), d.path()));
        QVERIFY(!Policy::tourShown(d.path()));
        Policy::markTourShown(d.path());
        QVERIFY(Policy::tourShown(d.path()));
        QVERIFY(!Policy::tourWanted(QStringLiteral("ro quiet"), d.path()));
    }

    void itNeverOpensOnLiveMedia()
    {
        QTemporaryDir d;
        Policy::markTourShown(d.path());
        QVERIFY(!Policy::openAtLogin(QStringLiteral("rd.live.image"), d.path(), QStringLiteral("missing")));
    }

    void itOpensOnceAndAShownWindowIsNotShownAgain()
    {
        QTemporaryDir d;
        const QString dir = d.path() + QStringLiteral("/nisse");
        QVERIFY(!Policy::dismissed(dir));
        Policy::markTourShown(dir);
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
