// SPDX-License-Identifier: GPL-2.0-or-later
// N-901q part 2: the Map Network Drive window's store: a shell script stands in for nisse-mounts.
#include "MountStore.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TstMountStore : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString script(const QByteArray &body)
    {
        const QString path = m_dir.filePath(QStringLiteral("nisse-mounts"));
        QFile::remove(path);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            qFatal("cannot write the script");
        file.write("#!/bin/sh\necho \"$@\" >> '" + m_dir.path().toUtf8() + "/ran'\n" + body + "\n");
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        file.close();
        return path;
    }

    QByteArray ran()
    {
        QFile f(m_dir.filePath(QStringLiteral("ran")));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private slots:
    void init()
    {
        QFile::remove(m_dir.filePath(QStringLiteral("ran")));
        QFile::remove(m_dir.filePath(QStringLiteral("stdin")));
    }

    void the_folder_box_understands_windows_nfs_and_url_forms()
    {
        auto is = [](const QString &text, const QString &kind, const QString &server, const QString &share) {
            const QVariantMap m = MountStore::parseFolder(text);
            QVERIFY2(m.value("kind").toString() == kind && m.value("server").toString() == server && m.value("share").toString() == share, qPrintable(text));
        };
        is(QStringLiteral("\\\\files.lan\\Photos"), "smb", "files.lan", "Photos");
        is(QStringLiteral("  \\\\files.lan\\Photos\\  "), "smb", "files.lan", "Photos");
        is(QStringLiteral("//files.lan/Photos/2026"), "smb", "files.lan", "Photos/2026");
        is(QStringLiteral("\\\\files.lan\\Photos\\2026"), "smb", "files.lan", "Photos/2026");
        is(QStringLiteral("smb://files.lan/My Share"), "smb", "files.lan", "My Share");
        is(QStringLiteral("nas.lan:/srv/media"), "nfs", "nas.lan", "/srv/media");
        is(QStringLiteral("nfs://nas.lan/srv/media"), "nfs", "nas.lan", "/srv/media");
        for (const QString &bad : {QString(), QStringLiteral("Photos"), QStringLiteral("\\\\files.lan"), QStringLiteral("C:\\Users"), QStringLiteral("http://x/y"), QStringLiteral("files.lan:")})
            QVERIFY2(MountStore::parseFolder(bad).isEmpty(), qPrintable(bad));
    }

    void the_list_is_read_and_the_free_letters_run_from_z_down_without_the_used_ones()
    {
        MountStore s(script(R"(echo '[{"name":"photos","kind":"smb","server":"files.lan","share":"Photos","letter":"Z","read_only":false,"connected":true},)"
                            R"({"name":"media","kind":"nfs","server":"nas","share":"/srv/media","letter":"Y","read_only":true,"connected":false}]')"));
        s.refresh();
        QTRY_COMPARE(s.drives().size(), 2);
        QVERIFY(!s.failed());
        QCOMPARE(s.freeLetters().first(), QStringLiteral("X"));
        QVERIFY(!s.freeLetters().contains(QStringLiteral("Z")) && !s.freeLetters().contains(QStringLiteral("Y")));
        QCOMPARE(s.freeLetters().last(), QStringLiteral("D"));
    }

    void a_list_that_is_not_json_is_a_failure_not_an_empty_list()
    {
        MountStore s(script("echo not json"));
        s.refresh();
        QTRY_VERIFY(s.failed());
        QVERIFY(s.drives().isEmpty());
        MountStore missing(m_dir.filePath(QStringLiteral("nothing-here")));
        missing.refresh();
        QTRY_VERIFY(missing.failed());
    }

    void mapping_a_share_gives_the_program_the_parts_and_the_password_only_on_standard_input()
    {
        MountStore s(script("if [ \"$1\" = add ]; then cat > '" + m_dir.path().toUtf8() + "/stdin'; fi\necho '[]'"));
        QSignalSpy done(&s, &MountStore::done);
        s.map(QStringLiteral("Z"), QStringLiteral("\\\\files.lan\\Photos"), QStringLiteral("bert"), QStringLiteral("hunter2"), true);
        QVERIFY(s.busy());
        QTRY_VERIFY(!s.busy());
        QCOMPARE(done.count(), 1);
        QVERIFY2(s.error().isEmpty(), qPrintable(s.error()));
        const QByteArray args = ran();
        QVERIFY2(args.contains("add --kind smb --server files.lan --share Photos --letter Z --read-only --username bert --password-stdin"), args.constData());
        QVERIFY2(!args.contains("hunter2"), "the password is never on the command line");
        QFile in(m_dir.filePath(QStringLiteral("stdin")));
        QVERIFY(in.open(QIODevice::ReadOnly));
        QCOMPARE(in.readAll(), QByteArray("hunter2\n"));
    }

    void a_guest_share_needs_no_login_and_an_nfs_share_cannot_have_one()
    {
        MountStore s(script("echo '[]'"));
        s.map(QStringLiteral("Y"), QStringLiteral("nas.lan:/srv/media"), {}, {}, false);
        QTRY_VERIFY(!s.busy());
        QVERIFY2(ran().contains("add --kind nfs --server nas.lan --share /srv/media --letter Y\n"), ran().constData());
        s.map(QStringLiteral("X"), QStringLiteral("nas.lan:/srv/media"), QStringLiteral("bert"), QStringLiteral("pw"), false);
        QVERIFY(!s.error().isEmpty());
        s.map(QStringLiteral("X"), QStringLiteral("\\\\a\\b"), QStringLiteral("bert"), {}, false);
        QVERIFY(!s.error().isEmpty());
        s.map(QStringLiteral("X"), QStringLiteral("nonsense"), {}, {}, false);
        QVERIFY(s.error().contains(QStringLiteral("server")));
        QVERIFY(!ran().contains("nonsense"));
    }

    void the_programs_own_sentence_is_what_the_person_reads_and_a_silent_failure_gets_ours()
    {
        MountStore s(script("echo 'nisse-mounts: Z: is already a network drive.' >&2\nexit 1"));
        QSignalSpy done(&s, &MountStore::done);
        s.map(QStringLiteral("Z"), QStringLiteral("\\\\a\\b"), {}, {}, false);
        QTRY_VERIFY(!s.busy());
        QCOMPARE(s.error(), QStringLiteral("Z: is already a network drive."));
        QCOMPARE(done.count(), 0);
        MountStore silent(script("exit 126"));
        silent.map(QStringLiteral("Z"), QStringLiteral("\\\\a\\b"), {}, {}, false);
        QTRY_VERIFY(!silent.busy());
        QCOMPARE(silent.error(), QStringLiteral("The drive was not mapped."));
    }

    void disconnecting_removes_by_name_and_one_job_runs_at_a_time()
    {
        MountStore s(script("sleep 1\necho '[]'"));
        s.disconnectDrive(QStringLiteral("photos"));
        QVERIFY(s.busy());
        s.disconnectDrive(QStringLiteral("media"));
        QTRY_VERIFY(!s.busy());
        QVERIFY(ran().contains("remove photos"));
        QVERIFY(!ran().contains("remove media"));
    }
};

QTEST_MAIN(TstMountStore)
#include "tst_mountstore.moc"
