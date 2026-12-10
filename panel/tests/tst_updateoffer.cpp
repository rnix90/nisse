// SPDX-License-Identifier: GPL-2.0-or-later
// N-704: the panel's side of the quiet updater. UpdateOffer says when "Updates Are Ready" is due (updates other than the
// security ones wait, nothing is running or waiting to be verified, and it was not offered in the last day) and what
// Install runs; IdleReporter keeps the file the root updater reads to know the person is away.
#include "IdleReporter.h"
#include "UpdateOffer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

class TstUpdateOffer : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    qint64 m_now = 1700000000;

    QString path(const QString &name) const { return m_dir.filePath(name); }

    void write(const QString &name, const QByteArray &text)
    {
        QFile file(path(name));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(text);
    }

    UpdateOffer offer()
    {
        UpdateOffer o(path(QStringLiteral("available")), path(QStringLiteral("state")), path(QStringLiteral("memory")));
        o.setClock([this] { return m_now; });
        return o;
    }

private slots:
    void init()
    {
        m_now = 1700000000;
        for (const QString &f : {QStringLiteral("available"), QStringLiteral("state"), QStringLiteral("memory")})
            QFile::remove(path(f));
    }

    void dueWhenOtherUpdatesWaitAndNothingIsPending()
    {
        write(QStringLiteral("available"), "security=2\nother=5\nchecked-at=1699990000\n");
        write(QStringLiteral("state"), "state=idle\n");
        UpdateOffer o = offer();
        QVERIFY(o.due());
        QCOMPARE(o.waiting(), 5);
    }

    void notDueWithOnlySecurityUpdatesOrNothingCounted()
    {
        write(QStringLiteral("available"), "security=2\nother=0\nchecked-at=1699990000\n");
        QVERIFY(!offer().due()); // the security ones go in by themselves
        QFile::remove(path(QStringLiteral("available")));
        QVERIFY(!offer().due());
        write(QStringLiteral("available"), "garbage\n");
        QVERIFY(!offer().due());
    }

    void notDueWhileAnUpdateRunsOrWaitsToBeVerified()
    {
        write(QStringLiteral("available"), "security=0\nother=5\nchecked-at=1699990000\n");
        for (const QByteArray &s : {QByteArray("running"), QByteArray("pending-verify")}) {
            write(QStringLiteral("state"), "state=" + s + "\n");
            QVERIFY2(!offer().due(), s.constData());
        }
        QFile::remove(path(QStringLiteral("state")));
        QVERIFY(offer().due()); // no state file yet: idle
    }

    void offeredOnceADay()
    {
        write(QStringLiteral("available"), "security=0\nother=5\nchecked-at=1699990000\n");
        UpdateOffer o = offer();
        QVERIFY(o.due());
        o.offered();
        QVERIFY(!offer().due());
        m_now += 86400 - 60;
        QVERIFY(!offer().due());
        m_now += 120;
        QVERIFY(offer().due());
    }

    void installRunsSafeApplyThroughPolkit()
    {
        QCOMPARE(UpdateOffer::installCommand(),
                 QStringList({QStringLiteral("pkexec"), QStringLiteral("/usr/bin/nisse-apply-updates"), QStringLiteral("run")}));
    }

    // review N-812d: a panel that crashed (or was killed) leaves its idle file behind; the next panel starts busy, so the updater
    // never takes a stale file for a person who is away
    void aNewPanelClearsAStaleIdleFile()
    {
        const QString file = path(QStringLiteral("run/nisse/stale-idle"));
        QDir().mkpath(QFileInfo(file).path());
        {
            QFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("1600000000\n");
        }
        IdleReporter reporter(file);
        QVERIFY(!QFile::exists(file));
    }

    void theIdleFileSaysWhenThePersonWentAwayAndGoesWhenTheyAreBack()
    {
        const QString file = path(QStringLiteral("run/nisse/idle-since"));
        {
            IdleReporter reporter(file);
            QVERIFY(!QFile::exists(file));
            reporter.idleSince(1700000000);
            QFile f(file);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(f.readAll().trimmed(), QByteArray("1700000000"));
            f.close();
            QCOMPARE(QFileInfo(QFileInfo(file).path()).permissions() & (QFile::ReadOther | QFile::WriteOther), QFile::Permissions());
            reporter.active();
            QVERIFY(!QFile::exists(file));
            reporter.idleSince(1700000500);
            QVERIFY(QFile::exists(file));
        }
        // a panel that quits leaves no stale idle behind: the session then counts as busy
        QVERIFY(!QFile::exists(file));
    }
};

QTEST_GUILESS_MAIN(TstUpdateOffer)
#include "tst_updateoffer.moc"
