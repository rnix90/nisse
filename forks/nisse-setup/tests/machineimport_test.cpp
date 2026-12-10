// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

// N-517b: the root helper's import from another nisse: nisse-machine's stage with the passphrase on stdin (the rest happens at
// the person's first login, after setup has made the account), and the answer in words. A script stands in for nisse-machine.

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

private Q_SLOTS:
    // setup creates the person's account only when it ends: the page stages and needs no account (ruling 2026-12-09)
    void onlyStageRunsAndTheRestWaitsForTheFirstLogin()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("args")));
        const QString program = script("echo \"$@\" >> '" + dir() + "/args'; cat > '" + dir() + "/pass'\n"
                                       "echo '{\"manifest\":{\"format\":1},\"choices\":\"imported 3 answers\",\"rest\":\"at the first login\"}'");
        const NisseImport::Result r = NisseImport::run(QStringLiteral("/run/media/x/STICK/home.nisse"), QStringLiteral("correct horse"), program);
        QVERIFY2(r.ok, qPrintable(r.message));
        QCOMPARE(said(QStringLiteral("args")), QByteArray("stage --file /run/media/x/STICK/home.nisse\n"));
        QCOMPARE(said(QStringLiteral("pass")), QByteArray("correct horse"));
        QCOMPARE(r.summary,
                 QStringLiteral("Your choices are filled in. The apps, keys, settings and passwords come in after you first log in."));
    }

    void choicesThatCouldNotBeAppliedAreNamed()
    {
        QCOMPARE(NisseImport::summary("{\"choices\":\"not applied: nisse-choices failed\"}"),
                 QStringLiteral("The choices could not be filled in (not applied: nisse-choices failed). The apps, keys, settings and "
                                "passwords come in after you first log in."));
        QCOMPARE(NisseImport::summary("{\"choices\":\"none in the file\"}"),
                 QStringLiteral("The apps, keys, settings and passwords come in after you first log in."));
    }

    void aWrongPassphraseStopsBeforeAnythingElse()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("args")));
        const QString program = script("echo \"$@\" >> '" + dir() + "/args'; cat >/dev/null\n"
                                       "echo '{\"error\":\"The passphrase is wrong, so nothing was imported.\"}'; exit 1");
        const NisseImport::Result r = NisseImport::run(QStringLiteral("/x.nisse"), QStringLiteral("nope"), program);
        QVERIFY(!r.ok);
        QCOMPARE(r.message, QStringLiteral("The passphrase is wrong, so nothing was imported."));
        QCOMPARE(said(QStringLiteral("args")), QByteArray("stage --file /x.nisse\n"));
    }

    // review of Milestone 2 (finding 9): a stage that does not finish in time is a failure, not a success
    void aStageThatDoesNotFinishInTimeFails()
    {
        const QString program = script("cat >/dev/null; sleep 5; echo '{\"choices\":\"imported 1 answers\"}'");
        const NisseImport::Result r = NisseImport::run(QStringLiteral("/x.nisse"), QStringLiteral("p"), program, 300);
        QVERIFY(!r.ok);
        QVERIFY2(r.message.contains(QStringLiteral("did not finish")), qPrintable(r.message));
    }

    void noFileIsRefused()
    {
        QVERIFY(!NisseImport::run(QString(), QStringLiteral("p"), script("exit 0")).ok);
    }
};

QTEST_GUILESS_MAIN(MachineImportTest)
#include "machineimport_test.moc"
