// SPDX-License-Identifier: GPL-2.0-or-later
// Saving a secret (N-706): the panel hands the value to nisse-secrets on its standard input, never on a command line and never
// through the daemon. A shell script stands in for nisse-secrets.
#include "SecretStore.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TstSecretStore : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString script(const QByteArray &body)
    {
        const QString path = m_dir.filePath(QStringLiteral("nisse-secrets"));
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
    void init()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("args")));
        QFile::remove(m_dir.filePath(QStringLiteral("value")));
    }

    void theValueGoesOnStdinNeverOnTheCommandLine()
    {
        SecretStore store(script("echo \"$@\" > '" + dir() + "/args'; cat > '" + dir() + "/value'"));
        QSignalSpy stored(&store, &SecretStore::stored);
        QCOMPARE(store.store(QStringLiteral("github-token"), QStringLiteral("ghp_s3cret")), QString());
        QCOMPARE(said(QStringLiteral("args")).trimmed(), QByteArray("store github-token"));
        QCOMPARE(said(QStringLiteral("value")), QByteArray("ghp_s3cret"));
        QCOMPARE(stored.count(), 1);
        QCOMPARE(stored.at(0).at(0).toString(), QStringLiteral("github-token"));
    }

    void aRefusalComesBackInWords()
    {
        SecretStore store(script("echo 'nisse-secrets: \"Bad\" is not a secret name.' >&2; exit 1"));
        const QString error = store.store(QStringLiteral("Bad"), QStringLiteral("x"));
        QVERIFY2(error.contains(QStringLiteral("not a secret name")), qPrintable(error));
        QVERIFY(!error.contains(QStringLiteral("nisse-secrets:")));
    }

    void aMissingProgramSaysSo()
    {
        SecretStore store(m_dir.filePath(QStringLiteral("not-there")));
        QVERIFY(!store.store(QStringLiteral("a"), QStringLiteral("b")).isEmpty());
    }

    void anEmptyValueOrNameIsNotSent()
    {
        SecretStore store(script("echo \"$@\" > '" + dir() + "/args'"));
        QVERIFY(!store.store(QStringLiteral("a"), QString()).isEmpty());
        QVERIFY(!store.store(QString(), QStringLiteral("b")).isEmpty());
        QVERIFY(!QFile::exists(m_dir.filePath(QStringLiteral("args"))));
    }
};

QTEST_GUILESS_MAIN(TstSecretStore)
#include "tst_secretstore.moc"
