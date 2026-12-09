// SPDX-License-Identifier: GPL-2.0-or-later
// N-517b: Export This Machine. The passphrase goes to nisse-machine on its standard input, never on a command line; the
// suggested place is a USB stick when one is in. A shell script stands in for nisse-machine.
#include "MachineExport.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TstMachineExport : public QObject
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

private slots:
    void thePassphraseGoesOnStdinAndTheResultComesBack()
    {
        MachineExport e(script("echo \"$@\" > '" + dir() + "/args'; cat > '" + dir() + "/pass'; echo '{\"parts\":[\"wallet\",\"ssh\"],\"skipped\":{\"gpg\":\"no secret keys\"}}'"));
        QSignalSpy finished(&e, &MachineExport::finished);
        QCOMPARE(e.start(QStringLiteral("/media/stick/this.nisse"), QStringLiteral("correct horse"), QStringLiteral("correct horse")), QString());
        QVERIFY(finished.wait(10000));
        QCOMPARE(said(QStringLiteral("args")).trimmed(), QByteArray("export --out /media/stick/this.nisse"));
        QCOMPARE(said(QStringLiteral("pass")), QByteArray("correct horse"));
        QCOMPARE(finished.at(0).at(0).toBool(), true);
        const QString summary = finished.at(0).at(1).toString();
        QVERIFY2(summary.contains(QStringLiteral("gpg")), qPrintable(summary));
    }

    void aRefusalComesBackInWords()
    {
        MachineExport e(script("cat >/dev/null; echo '{\"error\":\"Use a passphrase of at least 8 characters.\"}'; exit 1"));
        QSignalSpy finished(&e, &MachineExport::finished);
        e.start(QStringLiteral("/tmp/x.nisse"), QStringLiteral("abcdefgh"), QStringLiteral("abcdefgh"));
        QVERIFY(finished.wait(10000));
        QCOMPARE(finished.at(0).at(0).toBool(), false);
        QVERIFY(finished.at(0).at(1).toString().contains(QStringLiteral("8 characters")));
    }

    void mismatchedOrShortPassphrasesAreRefusedBeforeAnythingRuns()
    {
        MachineExport e(script("echo ran > '" + dir() + "/ran'"));
        QVERIFY(!e.start(QStringLiteral("/tmp/x.nisse"), QStringLiteral("abcdefgh"), QStringLiteral("abcdefgX")).isEmpty());
        QVERIFY(!e.start(QStringLiteral("/tmp/x.nisse"), QStringLiteral("short"), QStringLiteral("short")).isEmpty());
        QVERIFY(!e.start(QString(), QStringLiteral("abcdefgh"), QStringLiteral("abcdefgh")).isEmpty());
        QVERIFY(!QFile::exists(m_dir.filePath(QStringLiteral("ran"))));
    }

    void aUsbStickIsSuggestedFirst()
    {
        const QString media = m_dir.filePath(QStringLiteral("media"));
        const QString documents = m_dir.filePath(QStringLiteral("Documents"));
        QDir().mkpath(documents);
        QCOMPARE(MachineExport::suggestedFolder(media, documents), documents);
        QDir().mkpath(media + QStringLiteral("/STICK"));
        QCOMPARE(MachineExport::suggestedFolder(media, documents), media + QStringLiteral("/STICK"));
    }
};

QTEST_GUILESS_MAIN(TstMachineExport)
#include "tst_machineexport.moc"
