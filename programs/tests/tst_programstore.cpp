// SPDX-License-Identifier: GPL-2.0-or-later
// N-925h: the Installed Programs window's store: a shell script stands in for nisse-programs.
#include "ProgramStore.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TstProgramStore : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString script(const QByteArray &body)
    {
        const QString path = m_dir.filePath(QStringLiteral("nisse-programs"));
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

    static QByteArray list(const char *programs) { return QByteArray("echo '{\"programs\":[") + programs + "]}'"; }

private slots:
    void init() { QFile::remove(m_dir.filePath(QStringLiteral("ran"))); }

    void the_list_is_read_in_the_order_the_program_gives_it()
    {
        ProgramStore s(script(list(R"({"id":"a.desktop","name":"Alpha","icon":"a","source":"rpm","package":"alpha","removable":true,"why_not":null},)"
                                   R"({"id":"b.desktop","name":"Beta","icon":"b","source":"flatpak","package":"org.b.Beta","removable":false,"why_not":"This came with nisse, so it stays."})")));
        QVERIFY(s.programs().isEmpty());
        s.refresh();
        QVERIFY(s.loading());
        QTRY_VERIFY(!s.loading());
        QCOMPARE(s.programs().size(), 2);
        QCOMPARE(s.programs()[0].toMap().value("name").toString(), QStringLiteral("Alpha"));
        QCOMPARE(s.programs()[0].toMap().value("removable").toBool(), true);
        QCOMPARE(s.programs()[1].toMap().value("why_not").toString(), QStringLiteral("This came with nisse, so it stays."));
        QVERIFY(!s.failed());
        QCOMPARE(ran().trimmed(), QByteArray("list"));
    }

    void a_list_that_fails_or_makes_no_sense_is_a_failure_with_nothing_shown()
    {
        for (const char *body : {"exit 1", "echo nonsense", "echo '{}'"}) {
            ProgramStore s(script(body));
            s.refresh();
            QTRY_VERIFY2(!s.loading(), body);
            QVERIFY2(s.failed(), body);
            QVERIFY(s.programs().isEmpty());
        }
    }

    void a_missing_program_is_a_failure_too()
    {
        ProgramStore s(m_dir.filePath(QStringLiteral("nowhere")));
        s.refresh();
        QTRY_VERIFY(!s.loading());
        QVERIFY(s.failed());
    }

    void removing_runs_remove_for_that_id_one_at_a_time_and_lists_again()
    {
        ProgramStore s(script("if [ \"$1\" = remove ]; then sleep 0.3; exit 0; fi\n" + list(R"({"id":"a.desktop","name":"Alpha","icon":"","source":"rpm","package":"a","removable":true,"why_not":null})")));
        s.remove(QStringLiteral("a.desktop"));
        QCOMPARE(s.busy(), QStringLiteral("a.desktop"));
        s.remove(QStringLiteral("b.desktop")); // one at a time: ignored
        QCOMPARE(s.busy(), QStringLiteral("a.desktop"));
        QTRY_COMPARE(s.busy(), QString());
        QVERIFY2(ran().contains("remove a.desktop") && !ran().contains("remove b.desktop"), ran());
        QTRY_VERIFY(ran().contains("list"));
        QCOMPARE(s.error(), QString());
    }

    void a_removal_that_fails_says_what_the_program_said()
    {
        ProgramStore s(script("if [ \"$1\" = remove ]; then echo 'nisse-programs: This came with nisse, so it stays.' >&2; exit 1; fi\n" + list("")));
        s.remove(QStringLiteral("a.desktop"));
        QTRY_COMPARE(s.busy(), QString());
        QCOMPARE(s.errorId(), QStringLiteral("a.desktop"));
        QCOMPARE(s.error(), QStringLiteral("This came with nisse, so it stays."));
        // a later success clears it
        script(list(""));
        s.remove(QStringLiteral("a.desktop"));
        QTRY_COMPARE(s.busy(), QString());
        QCOMPARE(s.error(), QString());
    }

    void a_removal_that_says_nothing_still_says_not_removed()
    {
        ProgramStore s(script("[ \"$1\" = remove ] && exit 126\n" + list("")));
        s.remove(QStringLiteral("a.desktop"));
        QTRY_COMPARE(s.busy(), QString());
        QCOMPARE(s.error(), QStringLiteral("Not removed."));
    }
};

QTEST_GUILESS_MAIN(TstProgramStore)
#include "tst_programstore.moc"
