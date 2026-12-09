// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

// N-517b: the root helper's import from another nisse: which account gets it, the two steps of nisse-machine (stage with
// the passphrase on stdin, then finish into that account), and the report in words. A script stands in for nisse-machine.

#include "machineimport.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class MachineImportTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString script(const QByteArray &body)
    {
        const QString path = m_dir.filePath(QStringLiteral("nisse-machine"));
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

    const QString passwd = QStringLiteral(
        "root:x:0:0:root:/root:/bin/bash\n"
        "nisse-setup:x:960:960::/run/nisse-setup:/bin/bash\n"
        "svc:x:1001:1001::/var/svc:/sbin/nologin\n"
        "robin:x:1002:1002:Robin:/home/robin:/bin/bash\n"
        "bert:x:1000:1000:Bert:/home/bert:/bin/bash\n"
        "nobody:x:65534:65534::/:/sbin/nologin\n");

private Q_SLOTS:
    void thePersonIsTheFirstRegularAccount()
    {
        QCOMPARE(NisseImport::personAccount(passwd), QStringLiteral("bert"));
        QCOMPARE(NisseImport::personAccount(QStringLiteral("root:x:0:0::/root:/bin/bash\n")), QString());
    }

    void stageThenFinishIntoThePersonsAccount()
    {
        const QString program = script("echo \"$@\" >> '" + dir() + "/args'\n"
                                       "case \"$1\" in stage) cat > '" + dir() + "/pass'; echo '{\"manifest\":{}}' ;;\n"
                                       "finish) echo '{\"apps\":{\"installed\":[\"htop\"],\"missing\":[\"gone-app: No match\"]},\"home\":\"done\",\"wallet\":\"sealed for the first login\"}' ;; esac");
        const NisseImport::Result r = NisseImport::run(QStringLiteral("/run/media/x/STICK/home.nisse"), QStringLiteral("correct horse"), program, passwd);
        QVERIFY2(r.ok, qPrintable(r.message));
        QCOMPARE(said(QStringLiteral("args")), QByteArray("stage --file /run/media/x/STICK/home.nisse\nfinish --user bert\n"));
        QCOMPARE(said(QStringLiteral("pass")), QByteArray("correct horse"));
        QVERIFY2(r.summary.contains(QStringLiteral("1 app")), qPrintable(r.summary));
        QVERIFY2(r.summary.contains(QStringLiteral("gone-app")), qPrintable(r.summary));
        QVERIFY2(r.summary.contains(QStringLiteral("first log in")), qPrintable(r.summary));
    }

    void aWrongPassphraseStopsBeforeAnythingElse()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("args")));
        const QString program = script("echo \"$@\" >> '" + dir() + "/args'; cat >/dev/null\n"
                                       "echo '{\"error\":\"The passphrase is wrong, so nothing was imported.\"}'; exit 1");
        const NisseImport::Result r = NisseImport::run(QStringLiteral("/x.nisse"), QStringLiteral("nope"), program, passwd);
        QVERIFY(!r.ok);
        QCOMPARE(r.message, QStringLiteral("The passphrase is wrong, so nothing was imported."));
        QCOMPARE(said(QStringLiteral("args")), QByteArray("stage --file /x.nisse\n"));
    }

    void noAccountOrNoFileIsRefused()
    {
        QVERIFY(!NisseImport::run(QStringLiteral("/x.nisse"), QStringLiteral("p"), script("exit 0"), QStringLiteral("root:x:0:0::/root:/bin/bash\n")).ok);
        QVERIFY(!NisseImport::run(QString(), QStringLiteral("p"), script("exit 0"), passwd).ok);
    }
};

QTEST_GUILESS_MAIN(MachineImportTest)
#include "machineimport_test.moc"
