// SPDX-License-Identifier: GPL-2.0-or-later
// N-925j: libnisse-pathview, the one translation between real paths and Windows-style text, for the panel, kf6-kio and Dolphin (docs/experiences.md decision 4).
#include "pathview.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace Nisse::PathView;

class TstPathView : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    static QVector<Drive> drives()
    {
        return {{QLatin1Char('C'), QStringLiteral("/")}, {QLatin1Char('D'), QStringLiteral("/mnt/data")}, {QLatin1Char('E'), QStringLiteral("/run/media/bert/STICK")}};
    }
    static QString win(const QString &p) { return windowsPath(p, QStringLiteral("/home/bert"), drives()); }
    static QString real(const QString &t) { return realPath(t, QStringLiteral("/home/bert"), drives()); }

    QString file(const QString &name, const QByteArray &body, bool executable = false)
    {
        const QString path = m_dir.filePath(name);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            qFatal("cannot write the file");
        f.write(body);
        f.close();
        if (executable)
            f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return path;
    }

private slots:
    // ---- the translation to Windows-style text: the cases the panel's translator already had (N-925e)
    void the_home_folder_is_c_users_name()
    {
        QCOMPARE(win(QStringLiteral("/home/bert")), QStringLiteral("C:\\Users\\bert"));
        QCOMPARE(win(QStringLiteral("/home/bert/Documents/notes.txt")), QStringLiteral("C:\\Users\\bert\\Documents\\notes.txt"));
        QCOMPARE(win(QStringLiteral("/home/bert/Music/")), QStringLiteral("C:\\Users\\bert\\Music\\"));
        QCOMPARE(win(QStringLiteral("/home/anna/Pictures")), QStringLiteral("C:\\Users\\anna\\Pictures"));
    }

    void another_drive_gets_its_letter_and_the_longest_mount_wins()
    {
        QCOMPARE(win(QStringLiteral("/mnt/data/Photos/2026")), QStringLiteral("D:\\Photos\\2026"));
        QCOMPARE(win(QStringLiteral("/mnt/data")), QStringLiteral("D:\\"));
        QCOMPARE(win(QStringLiteral("/run/media/bert/STICK/backup.zip")), QStringLiteral("E:\\backup.zip"));
        // /mnt/database is not inside /mnt/data
        QCOMPARE(win(QStringLiteral("/mnt/database/x")), QStringLiteral("C:\\mnt\\database\\x"));
    }

    void the_system_disk_is_c()
    {
        QCOMPARE(win(QStringLiteral("/etc/nisse/choices.toml")), QStringLiteral("C:\\etc\\nisse\\choices.toml"));
        QCOMPARE(win(QStringLiteral("/")), QStringLiteral("C:\\"));
    }

    void a_home_that_is_not_under_home_is_still_the_persons_users_folder()
    {
        QCOMPARE(windowsPath(QStringLiteral("/var/home/bert/x"), QStringLiteral("/var/home/bert"), drives()), QStringLiteral("C:\\Users\\bert\\x"));
    }

    void this_pc_is_named_this_pc()
    {
        QCOMPARE(win(QStringLiteral("/home/bert/This PC")), QStringLiteral("This PC"));
        QCOMPARE(win(QStringLiteral("/home/bert/This PC/Data (D:)")), QStringLiteral("This PC\\Data (D:)"));
        QCOMPARE(win(QStringLiteral("/home/bert/This PCs")), QStringLiteral("C:\\Users\\bert\\This PCs"));
    }

    void what_is_not_an_absolute_path_is_returned_unchanged()
    {
        for (const QString &s : {QString(), QStringLiteral("relative/path"), QStringLiteral("C:\\Users\\bert"), QStringLiteral("smb://host/share"), QStringLiteral("~")})
            QCOMPARE(win(s), s);
    }

    // ---- and back: what a person types
    void a_typed_home_path_becomes_the_real_one()
    {
        QCOMPARE(real(QStringLiteral("C:\\Users\\bert\\Documents")), QStringLiteral("/home/bert/Documents"));
        QCOMPARE(real(QStringLiteral("C:\\Users\\bert")), QStringLiteral("/home/bert"));
        QCOMPARE(real(QStringLiteral("c:\\users\\bert\\x")), QStringLiteral("/home/bert/x"));
        QCOMPARE(real(QStringLiteral("C:\\Users\\anna\\Pictures")), QStringLiteral("/home/anna/Pictures"));
        QCOMPARE(real(QStringLiteral("C:\\Users")), QStringLiteral("/home"));
        QCOMPARE(realPath(QStringLiteral("C:\\Users\\bert\\x"), QStringLiteral("/var/home/bert"), drives()), QStringLiteral("/var/home/bert/x"));
    }

    void a_typed_drive_becomes_its_mount()
    {
        QCOMPARE(real(QStringLiteral("D:\\")), QStringLiteral("/mnt/data"));
        QCOMPARE(real(QStringLiteral("D:")), QStringLiteral("/mnt/data"));
        QCOMPARE(real(QStringLiteral("D:\\Photos\\2026")), QStringLiteral("/mnt/data/Photos/2026"));
        QCOMPARE(real(QStringLiteral("e:/backup.zip")), QStringLiteral("/run/media/bert/STICK/backup.zip"));
        QCOMPARE(real(QStringLiteral("C:\\")), QStringLiteral("/"));
        QCOMPARE(real(QStringLiteral("C:\\etc\\hosts")), QStringLiteral("/etc/hosts"));
    }

    void a_trailing_separator_the_person_typed_stays()
    {
        // a folder box writes /home/bert/Music/ and reads it back: the slash must survive the round trip
        QCOMPARE(real(QStringLiteral("C:\\Users\\bert\\Documents\\")), QStringLiteral("/home/bert/Documents/"));
        QCOMPARE(real(QStringLiteral("D:\\Photos\\")), QStringLiteral("/mnt/data/Photos/"));
        QCOMPARE(real(QStringLiteral("C:\\Users\\bert\\")), QStringLiteral("/home/bert/"));
        QCOMPARE(real(win(QStringLiteral("/home/bert/Music/"))), QStringLiteral("/home/bert/Music/"));
        QCOMPARE(real(QStringLiteral("D:\\")), QStringLiteral("/mnt/data"));
        QCOMPARE(real(QStringLiteral("C:\\")), QStringLiteral("/"));
    }

    void this_pc_typed_is_the_this_pc_folder()
    {
        QCOMPARE(real(QStringLiteral("This PC")), QStringLiteral("/home/bert/This PC"));
        QCOMPARE(real(QStringLiteral("this pc\\Data (D:)")), QStringLiteral("/home/bert/This PC/Data (D:)"));
    }

    void an_unknown_letter_or_a_real_path_or_anything_else_is_returned_unchanged()
    {
        for (const QString &s : {QStringLiteral("Z:\\x"), QStringLiteral("/home/bert/x"), QStringLiteral("relative"), QStringLiteral("smb://h/s"), QString(), QStringLiteral("C:foo"),
                                  QStringLiteral("CD:\\x"), QStringLiteral("1:\\x")})
            QCOMPARE(real(s), s);
    }

    void going_there_and_back_gives_the_same_path()
    {
        for (const QString &p : {QStringLiteral("/home/bert/Documents/a b.txt"), QStringLiteral("/mnt/data/x/y"), QStringLiteral("/etc"), QStringLiteral("/"), QStringLiteral("/home/anna"),
                                  QStringLiteral("/run/media/bert/STICK/z"), QStringLiteral("/home/bert/This PC")})
            QCOMPARE(real(win(p)), p);
    }

    // ---- the drives list
    void the_drives_come_from_the_programs_list_lines()
    {
        const auto d = parseDrives("C: Local Disk (C:) /\nD: Data (D:) /mnt/with space\nnonsense\n\nE: Stick (E:) /run/media/bert/STICK\n");
        QCOMPARE(d.size(), 3);
        QCOMPARE(d[1].letter, QLatin1Char('D'));
        QCOMPARE(d[1].mount, QStringLiteral("/mnt/with space"));
        QVERIFY(parseDrives("").isEmpty());
    }

    // ---- the person's view: only the Windows-like experience changes anything
    void a_unix_like_person_sees_real_paths_only()
    {
        View v(View::Sources{file("none", ""), file("none2", ""), QStringLiteral("/home/bert"), QString()});
        QVERIFY(!v.active());
        QCOMPARE(v.toWindows(QStringLiteral("/home/bert/x")), QStringLiteral("/home/bert/x"));
        QCOMPARE(v.toReal(QStringLiteral("C:\\Users\\bert\\x")), QStringLiteral("C:\\Users\\bert\\x"));
    }

    void the_persons_own_file_beats_the_systems_answer()
    {
        const QString mine = file("mine", "unix-like\n");
        const QString system = file("system", "windows-like\n");
        View own(View::Sources{mine, system, QStringLiteral("/home/bert"), QString()});
        QVERIFY(!own.active());
        View fallback(View::Sources{m_dir.filePath("no-such-file"), system, QStringLiteral("/home/bert"), QString()});
        QVERIFY(fallback.active());
        // a damaged or unknown word is ignored, never trusted
        View damaged(View::Sources{file("bad", "windows-like extra\n"), file("worse", "WINDOWS\n"), QStringLiteral("/home/bert"), QString()});
        QVERIFY(!damaged.active());
    }

    void a_windows_like_person_gets_the_translation_with_the_drives_from_the_program()
    {
        const QString drivesProgram = file("drives", "#!/bin/sh\nprintf 'C: Local Disk (C:) /\\nD: Data (D:) /mnt/data\\n'\n", true);
        View v(View::Sources{file("e", "windows-like\n"), m_dir.filePath("none"), QStringLiteral("/home/bert"), drivesProgram});
        QVERIFY(v.active());
        QCOMPARE(v.toWindows(QStringLiteral("/home/bert")), QStringLiteral("C:\\Users\\bert"));
        QCOMPARE(v.toWindows(QStringLiteral("/mnt/data/x")), QStringLiteral("D:\\x"));
        QCOMPARE(v.toReal(QStringLiteral("D:\\x")), QStringLiteral("/mnt/data/x"));
        QCOMPARE(v.toReal(QStringLiteral("C:\\Users\\bert\\Documents")), QStringLiteral("/home/bert/Documents"));
    }

    void a_missing_or_failing_drives_program_still_knows_c_and_the_home_folder()
    {
        View failing(View::Sources{file("e2", "windows-like\n"), m_dir.filePath("none"), QStringLiteral("/home/bert"), file("fail", "#!/bin/sh\nexit 3\n", true)});
        QVERIFY(failing.active());
        QCOMPARE(failing.toWindows(QStringLiteral("/home/bert/x")), QStringLiteral("C:\\Users\\bert\\x"));
        QCOMPARE(failing.toWindows(QStringLiteral("/mnt/data/x")), QStringLiteral("C:\\mnt\\data\\x"));
        View missing(View::Sources{file("e3", "windows-like\n"), m_dir.filePath("none"), QStringLiteral("/home/bert"), m_dir.filePath("nowhere")});
        QCOMPARE(missing.toWindows(QStringLiteral("/home/bert/x")), QStringLiteral("C:\\Users\\bert\\x"));
    }

    void a_drives_program_that_hangs_does_not_hang_the_caller()
    {
        QElapsedTimer t;
        t.start();
        View hang(View::Sources{file("e4", "windows-like\n"), m_dir.filePath("none"), QStringLiteral("/home/bert"), file("hang", "#!/bin/sh\nsleep 30\n", true)});
        QVERIFY(t.elapsed() < 6000);
        QCOMPARE(hang.toWindows(QStringLiteral("/home/bert")), QStringLiteral("C:\\Users\\bert"));
    }

    void reload_looks_again()
    {
        const QString exp = file("e5", "unix-like\n");
        View v(View::Sources{exp, m_dir.filePath("none"), QStringLiteral("/home/bert"), QString()});
        QVERIFY(!v.active());
        file("e5", "windows-like\n");
        v.reload();
        QVERIFY(v.active());
    }
};

QTEST_GUILESS_MAIN(TstPathView)
#include "tst_pathview.moc"
