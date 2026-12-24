// SPDX-License-Identifier: GPL-2.0-or-later
// N-928: the quiet look at the private network the person picked at setup: a stand-in `nisse-private-network status` answers, nothing is changed.
#include "PrivateNetworkWatch.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TstPrivateNetwork : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;

    QString program(const QString &body)
    {
        const QString path = dir.filePath(QStringLiteral("status"));
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            qFatal("cannot write the script");
        f.write(("#!/bin/sh\n" + body + "\n").toUtf8());
        f.close();
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return path;
    }

private slots:
    void signedOutStoppedAndNotInstalledCountAsDown()
    {
        for (const char *state : {"signed-out", "stopped", "not-installed"}) {
            PrivateNetworkWatch w(program(QStringLiteral("echo '{\"pick\":\"tailscale\",\"state\":\"%1\"}'").arg(QLatin1String(state))));
            QSignalSpy changed(&w, &PrivateNetworkWatch::changed);
            w.check();
            QTRY_VERIFY2(w.down(), state);
            QCOMPARE(changed.count(), 1);
        }
    }

    void connectedStartingNotPickedAndAnythingUnreadableSayNothing()
    {
        for (const char *body : {"echo '{\"state\":\"connected\"}'", "echo '{\"state\":\"starting\"}'", "echo '{\"state\":\"not-picked\"}'", "echo nonsense", "exit 1"}) {
            PrivateNetworkWatch w(program(QString::fromLatin1(body)));
            w.check();
            QTest::qWait(300);
            QVERIFY2(!w.down(), body);
        }
        PrivateNetworkWatch missing(dir.filePath(QStringLiteral("no-such-program")));
        missing.check();
        QTest::qWait(300);
        QVERIFY(!missing.down());
    }

    void itComesBackUpWhenTheNetworkDoes()
    {
        QFile::remove(dir.filePath(QStringLiteral("up")));
        PrivateNetworkWatch w(program(QStringLiteral("[ -e \"%1\" ] && echo '{\"state\":\"connected\"}' || echo '{\"state\":\"stopped\"}'").arg(dir.filePath(QStringLiteral("up")))));
        w.check();
        QTRY_VERIFY(w.down());
        QSignalSpy changed(&w, &PrivateNetworkWatch::changed);
        QFile up(dir.filePath(QStringLiteral("up")));
        QVERIFY(up.open(QIODevice::WriteOnly));
        up.close();
        w.check();
        QTRY_VERIFY(!w.down());
        QCOMPARE(changed.count(), 1);
    }

    void aSecondAnswerThatIsTheSameChangesNothing()
    {
        PrivateNetworkWatch w(program(QStringLiteral("echo '{\"state\":\"stopped\"}'")));
        w.check();
        QTRY_VERIFY(w.down());
        QSignalSpy changed(&w, &PrivateNetworkWatch::changed);
        w.check();
        QTest::qWait(300);
        QCOMPARE(changed.count(), 0);
    }
};

QTEST_GUILESS_MAIN(TstPrivateNetwork)
#include "tst_privatenetwork.moc"
