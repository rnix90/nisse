// SPDX-License-Identifier: GPL-2.0-or-later
// N-518d: Settings' Unlock with This Computer's Chip. The state comes from `nisse-tpm-unlock status` (no root needed); turning
// it on or off runs the helper as root through pkexec, the disk passphrase on its standard input, never on a command line.
// Shell scripts stand in for the helper and for pkexec.
#include "TpmUnlock.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QtTest>

class TstTpmUnlock : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString script(const QString &name, const QByteArray &body)
    {
        const QString path = m_dir.filePath(name);
        QFile::remove(path);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            qFatal("cannot write the script");
        file.write("#!/bin/sh\n" + body + "\n");
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return path;
    }

    QByteArray said(const QString &name)
    {
        QFile file(m_dir.filePath(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    QByteArray dir() const { return m_dir.path().toUtf8(); }

    // the helper: status from a marker file; enable takes "right pass" only
    QString helper()
    {
        return script(QStringLiteral("nisse-tpm-unlock"),
                      "d='" + dir() + "'\n"
                      "case \"$1\" in\n"
                      "status) [ -e \"$d/on\" ] && on=true || on=false; echo \"{\\\"available\\\": true, \\\"on\\\": $on, \\\"why\\\": \\\"\\\"}\" ;;\n"
                      "enable) cat > \"$d/pass\"; [ \"$(head -n 1 \"$d/pass\")\" = 'right pass' ] || { echo 'The passphrase is wrong, so nothing was changed.'; exit 1; }\n"
                      "        touch \"$d/on\"; echo 'The chip now unlocks the disk. The passphrase still works too.' ;;\n"
                      "disable) rm -f \"$d/on\"; echo 'The chip no longer unlocks the disk; the passphrase does.' ;;\n"
                      "esac");
    }

    // pkexec: records its arguments and runs the rest
    QString pkexec()
    {
        return script(QStringLiteral("pkexec"), "echo \"$@\" >> '" + dir() + "/pkexec.log'\nexec \"$@\"");
    }

private slots:
    void theStateComesFromStatus()
    {
        TpmUnlock t({pkexec(), helper()}, helper());
        QTRY_VERIFY(t.available());
        QVERIFY(!t.on());
    }

    // review N-812d: the status is read in the background, so a slow helper never holds up the panel's start
    void aSlowStatusDoesNotHoldUpThePanel()
    {
        const QString slow = script(QStringLiteral("slow-status"), "sleep 3; echo '{\"available\": true, \"on\": false, \"why\": \"\"}'");
        QElapsedTimer clock;
        clock.start();
        TpmUnlock t({pkexec(), slow}, slow);
        QVERIFY2(clock.elapsed() < 1000, "the panel waited for the status helper");
        QVERIFY(!t.available());
        QTRY_VERIFY_WITH_TIMEOUT(t.available(), 10000);
    }

    void turningOnRunsTheHelperAsRootWithThePassphraseOnStdin()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("on")));
        QFile::remove(m_dir.filePath(QStringLiteral("pkexec.log")));
        TpmUnlock t({pkexec(), helper()}, helper());
        QSignalSpy done(&t, &TpmUnlock::finished);
        QCOMPARE(t.turnOn(QStringLiteral("right pass"), QStringLiteral("boot menu pw 1"), QStringLiteral("boot menu pw 1")), QString());
        QVERIFY(t.busy());
        QVERIFY(done.wait(10000));
        QCOMPARE(done.first().at(0).toBool(), true);
        QCOMPARE(done.first().at(1).toString(), QStringLiteral("The chip now unlocks the disk. The passphrase still works too."));
        QCOMPARE(said(QStringLiteral("pass")), QByteArray("right pass\nboot menu pw 1\n"));
        QVERIFY2(!said(QStringLiteral("pkexec.log")).contains("right pass"), "the passphrase was on a command line");
        QVERIFY2(!said(QStringLiteral("pkexec.log")).contains("boot menu pw 1"), "the boot menu password was on a command line");
        QVERIFY(said(QStringLiteral("pkexec.log")).endsWith("nisse-tpm-unlock enable\n"));
        QVERIFY(!t.busy());
        QVERIFY(t.on());
    }

    void aWrongPassphraseComesBackInItsOwnWords()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("on")));
        TpmUnlock t({pkexec(), helper()}, helper());
        QSignalSpy done(&t, &TpmUnlock::finished);
        t.turnOn(QStringLiteral("nope"), QStringLiteral("boot menu pw 1"), QStringLiteral("boot menu pw 1"));
        QVERIFY(done.wait(10000));
        QCOMPARE(done.first().at(0).toBool(), false);
        QCOMPARE(done.first().at(1).toString(), QStringLiteral("The passphrase is wrong, so nothing was changed."));
        QVERIFY(!t.on());
    }

    void anEmptyPassphraseIsRefusedBeforeAnythingRuns()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("pkexec.log")));
        TpmUnlock t({pkexec(), helper()}, helper());
        QCOMPARE(t.turnOn(QString(), QStringLiteral("boot menu pw 1"), QStringLiteral("boot menu pw 1")), QStringLiteral("Type the disk passphrase."));
        QCOMPARE(t.turnOn(QStringLiteral("right pass"), QStringLiteral("short"), QStringLiteral("short")),
                 QStringLiteral("Choose a boot menu password of at least 8 characters."));
        QCOMPARE(t.turnOn(QStringLiteral("right pass"), QStringLiteral("boot menu pw 1"), QStringLiteral("boot menu pw 2")),
                 QStringLiteral("The two boot menu passwords are not the same."));
        QVERIFY(!t.busy());
        QVERIFY(!QFile::exists(m_dir.filePath(QStringLiteral("pkexec.log"))));
    }

    // review of Milestone 2 (finding 14): a root helper that cannot be started ends the attempt in words; the switch is
    // not left busy until the panel restarts
    void aHelperThatCannotStartLeavesTheSwitchUsable()
    {
        TpmUnlock t({m_dir.filePath(QStringLiteral("no-such-pkexec")), helper()}, helper());
        QSignalSpy done(&t, &TpmUnlock::finished);
        QCOMPARE(t.turnOn(QStringLiteral("right pass"), QStringLiteral("boot menu pw 1"), QStringLiteral("boot menu pw 1")), QString());
        QVERIFY(done.wait(10000));
        QCOMPARE(done.first().at(0).toBool(), false);
        QCOMPARE(done.first().at(1).toString(), QStringLiteral("The chip unlock helper could not be started."));
        QVERIFY(!t.busy());
    }

    void turningOffRunsDisable()
    {
        QFile f(m_dir.filePath(QStringLiteral("on")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        TpmUnlock t({pkexec(), helper()}, helper());
        QTRY_VERIFY(t.on());
        QSignalSpy done(&t, &TpmUnlock::finished);
        t.turnOff();
        QVERIFY(done.wait(10000));
        QCOMPARE(done.first().at(0).toBool(), true);
        QVERIFY(said(QStringLiteral("pkexec.log")).endsWith("nisse-tpm-unlock disable\n"));
        QVERIFY(!t.on());
    }
};

QTEST_MAIN(TstTpmUnlock)
#include "tst_tpmunlock.moc"
