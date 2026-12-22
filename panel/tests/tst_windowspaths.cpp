// SPDX-License-Identifier: GPL-2.0-or-later
// N-925e: Windows-style paths in the AI's replies for a person in the Windows-like Experience: both paths where the AI names one, only the real path otherwise.
#include "WindowsPaths.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TstWindowsPaths : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString script(const QString &name, const QByteArray &body)
    {
        const QString path = m_dir.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            qFatal("cannot write the script");
        file.write("#!/bin/sh\n" + body + "\n");
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return path;
    }

    static QVector<WindowsPaths::Drive> drives()
    {
        return {{QLatin1Char('C'), QStringLiteral("/")}, {QLatin1Char('D'), QStringLiteral("/mnt/data")}, {QLatin1Char('E'), QStringLiteral("/run/media/bert/STICK")}};
    }

    static QString say(const QString &text) { return WindowsPaths::translate(text, QStringLiteral("/home/bert"), drives()); }

private slots:
    void a_path_in_the_home_folder_is_said_both_ways_the_first_time()
    {
        QCOMPARE(say(QStringLiteral("I saved it in /home/bert/Documents/notes.txt for you.")),
                 QStringLiteral("I saved it in C:\\Users\\bert\\Documents\\notes.txt, which is /home/bert/Documents/notes.txt for you."));
    }

    void the_same_path_again_is_only_the_windows_path()
    {
        QCOMPARE(say(QStringLiteral("See /home/bert/a.txt. Then open /home/bert/a.txt again.")),
                 QStringLiteral("See C:\\Users\\bert\\a.txt, which is /home/bert/a.txt. Then open C:\\Users\\bert\\a.txt again."));
    }

    void the_home_folder_itself_and_a_trailing_slash()
    {
        QCOMPARE(say(QStringLiteral("Your home is /home/bert.")), QStringLiteral("Your home is C:\\Users\\bert, which is /home/bert."));
        QCOMPARE(say(QStringLiteral("Look in /home/bert/Music/ now")), QStringLiteral("Look in C:\\Users\\bert\\Music\\, which is /home/bert/Music/ now"));
    }

    void a_path_under_another_drives_mount_gets_that_drives_letter()
    {
        QCOMPARE(say(QStringLiteral("The photos are in /mnt/data/Photos/2026.")), QStringLiteral("The photos are in D:\\Photos\\2026, which is /mnt/data/Photos/2026."));
        QCOMPARE(say(QStringLiteral("Copied to /run/media/bert/STICK/backup.zip")), QStringLiteral("Copied to E:\\backup.zip, which is /run/media/bert/STICK/backup.zip"));
    }

    void the_longest_mount_wins_and_a_lookalike_is_not_a_drive()
    {
        // /mnt/database is not inside /mnt/data
        QCOMPARE(say(QStringLiteral("Open /mnt/database/x.")), QStringLiteral("Open C:\\mnt\\database\\x, which is /mnt/database/x."));
    }

    void a_system_path_is_on_c()
    {
        QCOMPARE(say(QStringLiteral("The setting is in /etc/nisse/choices.toml.")), QStringLiteral("The setting is in C:\\etc\\nisse\\choices.toml, which is /etc/nisse/choices.toml."));
    }

    void what_is_not_a_path_is_left_alone()
    {
        for (const QString &text : {QStringLiteral("Visit https://example.com/home/bert/x for more."), QStringLiteral("Use and/or the other."), QStringLiteral("About 3/4 of it."),
                                     QStringLiteral("The ratio is 1/2 and 10/20."), QStringLiteral("Not a root: /nonsense/thing."), QStringLiteral("A lone / slash."),
                                     QStringLiteral("mailto:/home is odd")}) {
            QCOMPARE(say(text), text);
        }
    }

    void code_stays_exactly_as_the_ai_wrote_it()
    {
        const QString fenced = QStringLiteral("Run this:\n```\nls /home/bert/Documents\n```\nthen look in /home/bert/Documents.");
        QCOMPARE(say(fenced), QStringLiteral("Run this:\n```\nls /home/bert/Documents\n```\nthen look in C:\\Users\\bert\\Documents, which is /home/bert/Documents."));
        QCOMPARE(say(QStringLiteral("Type `cd /home/bert` and press Enter.")), QStringLiteral("Type `cd /home/bert` and press Enter."));
    }

    void a_reply_that_already_gives_both_is_not_given_twice()
    {
        const QString already = QStringLiteral("It is in C:\\Users\\bert\\Documents, which is /home/bert/Documents. Open /home/bert/Documents/a.txt.");
        QCOMPARE(say(already),
                 QStringLiteral("It is in C:\\Users\\bert\\Documents, which is /home/bert/Documents. Open C:\\Users\\bert\\Documents\\a.txt, which is /home/bert/Documents/a.txt."));
    }

    void a_path_cut_off_by_a_streaming_chunk_is_translated_as_far_as_it_goes_and_corrected_by_the_next_chunk()
    {
        QCOMPARE(say(QStringLiteral("Saved to /home/ber")), QStringLiteral("Saved to C:\\Users\\ber, which is /home/ber"));
        QCOMPARE(say(QStringLiteral("Saved to /home/bert")), QStringLiteral("Saved to C:\\Users\\bert, which is /home/bert"));
    }

    void another_persons_home_folder_is_also_under_users()
    {
        QCOMPARE(say(QStringLiteral("Anna keeps it in /home/anna/Pictures.")), QStringLiteral("Anna keeps it in C:\\Users\\anna\\Pictures, which is /home/anna/Pictures."));
    }

    void the_text_is_never_longer_than_needed_and_empty_stays_empty()
    {
        QCOMPARE(say(QString()), QString());
        QCOMPARE(say(QStringLiteral("no paths here at all")), QStringLiteral("no paths here at all"));
    }

    // ---- the object: it asks the two programs and speaks only for the Windows-like experience

    void in_the_unix_like_experience_nothing_is_changed()
    {
        WindowsPaths p(script("exp-unix", "echo unix-like"), script("drives-unused", "exit 1"), QStringLiteral("/home/bert"));
        p.refresh();
        QTRY_VERIFY(p.ready());
        QVERIFY(!p.active());
        QCOMPARE(p.annotate(QStringLiteral("See /home/bert/x.")), QStringLiteral("See /home/bert/x."));
    }

    void in_the_windows_like_experience_the_drives_come_from_the_program()
    {
        WindowsPaths p(script("exp-win", "echo windows-like"), script("drives", "printf 'C: Local Disk (C:) /\\nD: Data (D:) /mnt/data\\n'"), QStringLiteral("/home/bert"));
        QSignalSpy changed(&p, &WindowsPaths::changed);
        p.refresh();
        QTRY_VERIFY(p.active());
        QCOMPARE(p.annotate(QStringLiteral("In /mnt/data/x.")), QStringLiteral("In D:\\x, which is /mnt/data/x."));
        QVERIFY(changed.count() >= 1);
    }

    void a_missing_or_failing_program_means_the_real_paths_stay()
    {
        WindowsPaths missing(m_dir.filePath("nowhere"), m_dir.filePath("nowhere too"), QStringLiteral("/home/bert"));
        missing.refresh();
        QTRY_VERIFY(missing.ready());
        QVERIFY(!missing.active());
        WindowsPaths failing(script("exp-fail", "exit 3"), script("drives-fail", "exit 3"), QStringLiteral("/home/bert"));
        failing.refresh();
        QTRY_VERIFY(failing.ready());
        QVERIFY(!failing.active());
        // windows-like but no drive list: the system disk and the home folder are still known
        WindowsPaths nodrives(script("exp-win2", "echo windows-like"), script("drives-none", "exit 1"), QStringLiteral("/home/bert"));
        nodrives.refresh();
        QTRY_VERIFY(nodrives.active());
        QCOMPARE(nodrives.annotate(QStringLiteral("In /home/bert/x.")), QStringLiteral("In C:\\Users\\bert\\x, which is /home/bert/x."));
    }
};

QTEST_GUILESS_MAIN(TstWindowsPaths)
#include "tst_windowspaths.moc"
