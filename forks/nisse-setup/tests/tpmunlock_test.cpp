// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

// N-518d: the root helper's Unlock With This Computer's Chip: nisse-tpm-unlock enable with the disk passphrase on stdin (never
// an argument), and its one-line answer handed back, a refusal as the error. A script stands in for nisse-tpm-unlock.

#include "tpmunlock.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TpmUnlockTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString script(const QByteArray &body)
    {
        const QString path = m_dir.filePath(QStringLiteral("nisse-tpm-unlock"));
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
    void enableGetsThePassphraseOnStdinOnly()
    {
        const QString program = script("echo \"$@\" > '" + dir() + "/args'; cat > '" + dir() + "/pass'\n"
                                       "echo 'The chip now unlocks the disk. The passphrase still works too.'");
        const NisseTpm::Result r = NisseTpm::enable(QStringLiteral("disk pass"), QStringLiteral("boot menu pw 1"), program);
        QVERIFY2(r.ok, qPrintable(r.message));
        QCOMPARE(said(QStringLiteral("args")), QByteArray("enable\n"));
        QCOMPARE(said(QStringLiteral("pass")), QByteArray("disk pass\nboot menu pw 1\n"));
        QCOMPARE(r.message, QStringLiteral("The chip now unlocks the disk. The passphrase still works too."));
    }

    void aRefusalIsTheErrorInItsOwnWords()
    {
        const QString program = script("cat >/dev/null; echo 'The passphrase is wrong, so nothing was changed.'; exit 1");
        const NisseTpm::Result r = NisseTpm::enable(QStringLiteral("nope"), QStringLiteral("boot menu pw 1"), program);
        QVERIFY(!r.ok);
        QCOMPARE(r.message, QStringLiteral("The passphrase is wrong, so nothing was changed."));
    }

    // review of Milestone 2 (finding 9): the helper is waited for to the end (it rebuilds the boot images), never killed
    // half way; a wait that runs out says so instead of reporting success
    void aHelperThatDoesNotFinishInTimeIsNotASuccess()
    {
        const QString program = script("cat >/dev/null; sleep 5; echo 'The chip now unlocks the disk. The passphrase still works too.'");
        const NisseTpm::Result r = NisseTpm::enable(QStringLiteral("disk pass"), QStringLiteral("boot menu pw 1"), program, 300);
        QVERIFY(!r.ok);
        QVERIFY2(r.message.contains(QStringLiteral("still running")), qPrintable(r.message));
    }

    void anEmptyPassphraseIsRefusedBeforeAnythingRuns()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("args")));
        const QString program = script("echo \"$@\" > '" + dir() + "/args'");
        QVERIFY(!NisseTpm::enable(QString(), QStringLiteral("boot menu pw 1"), program).ok);
        // the boot menu password locks GRUB's editor; the chip is not turned on without one (review of Milestone 2, finding 8)
        const NisseTpm::Result r = NisseTpm::enable(QStringLiteral("disk pass"), QStringLiteral("short"), program);
        QVERIFY(!r.ok);
        QCOMPARE(r.message, QStringLiteral("Choose a boot menu password of at least 8 characters."));
        QVERIFY(!NisseTpm::enable(QStringLiteral("disk pass"), QStringLiteral("boot menu\npw 1"), program).ok);
        QVERIFY(!QFile::exists(m_dir.filePath(QStringLiteral("args"))));
    }
};

QTEST_GUILESS_MAIN(TpmUnlockTest)
#include "tpmunlock_test.moc"
