// SPDX-License-Identifier: GPL-2.0-or-later
// The install choices as Settings reads and changes them (N-306h): shell scripts stand in for the three programs.
#include "ChoiceStore.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TstChoiceStore : public QObject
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

    QByteArray said(const QString &name)
    {
        QFile file(m_dir.filePath(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
    }

    // `elevate` records what it was asked to run, then does as told.
    QString elevate(const QByteArray &then)
    {
        return script("elevate", "echo \"$@\" >> '" + m_dir.path().toUtf8() + "/ran'\n" + then);
    }

    QString choices(const QByteArray &body = "echo '[{\"id\":\"ssh\"}]'")
    {
        return script("choices", "echo \"$@\" >> '" + m_dir.path().toUtf8() + "/listed'\n" + body);
    }

    QString extras(const QByteArray &body = "echo '{\"items\":[],\"reboot\":false}'") { return script("extras", body); }

    // N-925a: the person's own experience is read and set by a program that needs no password
    QString experience(const QByteArray &body = "[ \"$1\" = status ] && echo windows-like")
    {
        return script("experience", "echo \"$@\" >> '" + m_dir.path().toUtf8() + "/experienced'\n" + body);
    }

private slots:
    void init()
    {
        QFile::remove(m_dir.filePath("ran"));
        QFile::remove(m_dir.filePath("listed"));
        QFile::remove(m_dir.filePath("experienced"));
    }

    void a_listing_is_handed_on_as_it_came()
    {
        ChoiceStore store(choices(), extras(), elevate("exit 0"));
        store.refresh();
        QTRY_COMPARE(store.choices(), QStringLiteral("[{\"id\":\"ssh\"}]\n"));
        QTRY_COMPARE(store.extras(), QStringLiteral("{\"items\":[],\"reboot\":false}\n"));
        QVERIFY(!store.failed());
        // every stage: Settings lists what the first-boot questions do not (N-901d)
        QCOMPARE(said("listed"), QByteArray("list --json"));
    }

    void a_listing_that_fails_or_makes_no_sense_is_a_failure()
    {
        for (const char *body : {"exit 1", "echo nonsense", "echo '{}'"}) {
            ChoiceStore store(choices(body), extras(), elevate("exit 0"));
            store.refresh();
            QTRY_VERIFY2(store.failed(), body);
            QCOMPARE(store.choices(), QString());
        }
        ChoiceStore store(choices(), extras("exit 1"), elevate("exit 0"));
        store.refresh();
        QTRY_VERIFY(store.failed());
        // and a later good listing clears it
        extras();
        store.refresh();
        QTRY_VERIFY(!store.failed());
    }

    void without_the_programs_there_is_nothing_and_no_failure()
    {
        ChoiceStore store(m_dir.filePath("absent"), m_dir.filePath("absent too"), elevate("exit 0"));
        QSignalSpy changed(&store, &ChoiceStore::changed);
        store.refresh();
        QTRY_VERIFY(changed.count() > 0);
        QCOMPARE(store.choices(), QString());
        QVERIFY(!store.failed());
    }

    void a_change_asks_for_exactly_that_command_and_lists_again()
    {
        const QString engine = choices();
        ChoiceStore store(engine, extras(), elevate("sleep 0.3"));
        store.change("ssh", "true");
        QCOMPARE(store.busy(), QStringLiteral("ssh"));
        // one at a time
        store.change("sunshine", "true");
        QCOMPARE(store.busy(), QStringLiteral("ssh"));
        QTRY_COMPARE(store.busy(), QString());
        QCOMPARE(said("ran"), (engine + " change ssh true").toUtf8());
        QTRY_VERIFY(!said("listed").isEmpty());
        QCOMPARE(store.error(), QString());
    }

    void an_empty_list_is_sent_as_one_empty_argument()
    {
        ChoiceStore store(choices(), extras(), elevate("echo \"$#\" > '" + m_dir.path().toUtf8() + "/count'"));
        store.change("extras", "");
        QTRY_COMPARE(store.busy(), QString());
        QCOMPARE(said("count"), QByteArray("4"));
    }

    void a_dismissed_or_refused_password_box_says_not_changed()
    {
        for (const char *code : {"exit 126", "exit 127"}) {
            ChoiceStore store(choices(), extras(), elevate(code));
            store.change("ssh", "true");
            QTRY_COMPARE(store.busy(), QString());
            QCOMPARE(store.errorId(), QStringLiteral("ssh"));
            QCOMPARE(store.error(), QStringLiteral("Not changed."));
        }
    }

    void a_change_that_fails_says_what_the_engine_said()
    {
        ChoiceStore store(choices(), extras(), elevate("echo noise >&2; echo 'error: it went wrong' >&2; exit 1"));
        store.change("ssh", "true");
        QTRY_COMPARE(store.error(), QStringLiteral("it went wrong"));
        QCOMPARE(store.errorId(), QStringLiteral("ssh"));
        QTRY_VERIFY(!said("listed").isEmpty());
        // trying again starts clean
        elevate("exit 0");
        store.change("ssh", "true");
        QCOMPARE(store.error(), QString());
    }

    // The panel may be closed or restarted during a long install: what is running as root goes on, and nothing waits.
    void a_change_goes_on_after_the_store_is_gone()
    {
        auto *store = new ChoiceStore(choices(), extras(), elevate("sleep 1; : > '" + m_dir.path().toUtf8() + "/done'"));
        store->change("ssh", "true");
        QTRY_VERIFY(!said("ran").isEmpty());
        QElapsedTimer taken;
        taken.start();
        delete store;
        QVERIFY2(taken.elapsed() < 500, "closing waited for the change");
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(m_dir.filePath("done")), 5000);
    }

    // The sidebar gets out of the password box's way until the engine says it is running.
    void it_is_asking_until_the_engine_says_it_has_begun()
    {
        ChoiceStore store(choices(), extras(), elevate("sleep 0.5; echo changing; sleep 1"));
        QVERIFY(!store.asking());
        QSignalSpy asked(&store, &ChoiceStore::askingChanged);
        store.change("ssh", "true");
        QVERIFY(store.asking());
        QTRY_VERIFY_WITH_TIMEOUT(!store.asking(), 5000);
        QCOMPARE(store.busy(), QStringLiteral("ssh"));
        QTRY_COMPARE_WITH_TIMEOUT(store.busy(), QString(), 5000);
        QCOMPARE(asked.count(), 2);
    }

    void a_box_that_is_left_is_no_longer_asking()
    {
        for (const QString &program : {elevate("exit 127"), m_dir.filePath("absent")}) {
            ChoiceStore store(choices(), extras(), program);
            store.change("ssh", "true");
            QTRY_COMPARE(store.busy(), QString());
            QVERIFY(!store.asking());
        }
    }

    void a_refusal_because_another_change_runs_is_a_sentence()
    {
        ChoiceStore store(choices(), extras(), elevate("echo 'error: another change is being made' >&2; exit 1"));
        store.change("ssh", "true");
        QTRY_COMPARE(store.error(), QStringLiteral("Another change is running."));
    }

    // Apply waits for this before it says what goes.
    void it_says_when_the_list_of_options_is_in()
    {
        ChoiceStore store(choices(), extras(), elevate("exit 0"));
        QSignalSpy listed(&store, &ChoiceStore::extrasListed);
        store.refresh();
        QTRY_COMPARE(listed.count(), 1);
        QVERIFY(!store.extras().isEmpty());
    }

    // the local model stays when Claude is chosen again, until it is removed from here
    void it_says_whether_the_local_model_is_kept()
    {
        ChoiceStore kept(choices(), extras(), elevate("exit 0"), script("eye", "[ \"$1\" = files ] && echo kept"));
        kept.refresh();
        QTRY_VERIFY(kept.eyeKept());
        ChoiceStore none(choices(), extras(), elevate("exit 0"), script("eye", "echo none"));
        QSignalSpy changed(&none, &ChoiceStore::changed);
        none.refresh();
        QTRY_VERIFY(changed.count() >= 3);
        QVERIFY(!none.eyeKept());
        ChoiceStore absent(choices(), extras(), elevate("exit 0"), m_dir.filePath("no eye here"));
        absent.refresh();
        QTRY_VERIFY(!absent.choices().isEmpty());
        QVERIFY(!absent.eyeKept());
        QVERIFY(!absent.failed());
    }

    void removing_the_local_model_asks_for_a_password_for_its_one_action()
    {
        const QString eye = script("eye", "echo kept");
        ChoiceStore store(choices(), extras(), elevate("echo 'error: choose Claude first' >&2; exit 1"), eye);
        store.removeEye();
        QCOMPARE(store.busy(), QStringLiteral("eye"));
        QVERIFY(store.asking());
        QTRY_COMPARE(store.busy(), QString());
        QCOMPARE(said("ran"), eye.toUtf8() + " remove");
        QCOMPARE(store.errorId(), QStringLiteral("eye"));
        QCOMPARE(store.error(), QStringLiteral("choose Claude first"));
    }

    void a_password_program_that_is_missing_is_said()
    {
        ChoiceStore store(choices(), extras(), m_dir.filePath("absent"));
        store.change("ssh", "true");
        QTRY_COMPARE(store.busy(), QString());
        QCOMPARE(store.error(), QStringLiteral("Not changed."));
    }

    // ---- N-925a: the experience is the person's own, so it is read and changed as the person

    void the_experience_in_the_list_is_the_persons_own_not_the_systems()
    {
        const QString list = choices("echo '[{\"id\":\"ssh\",\"current\":\"false\"},{\"id\":\"experience\",\"current\":\"unix-like\",\"effective\":\"unix-like\"}]'");
        ChoiceStore store(list, extras(), elevate("exit 0"), QStringLiteral("/nonexistent-eye"), experience());
        store.refresh();
        QTRY_VERIFY(!store.choices().isEmpty());
        QTRY_VERIFY2(store.choices().contains(QStringLiteral("windows-like")), qPrintable(store.choices()));
        const QJsonArray array = QJsonDocument::fromJson(store.choices().toUtf8()).array();
        QCOMPARE(array.size(), 2);
        QCOMPARE(array[0].toObject().value("current").toString(), QStringLiteral("false"));
        QCOMPARE(array[1].toObject().value("current").toString(), QStringLiteral("windows-like"));
        QCOMPARE(array[1].toObject().value("effective").toString(), QStringLiteral("windows-like"));
    }

    void a_list_without_the_experience_is_handed_on_unchanged()
    {
        ChoiceStore store(choices(), extras(), elevate("exit 0"), QStringLiteral("/nonexistent-eye"), experience());
        store.refresh();
        QTRY_COMPARE(store.choices(), QStringLiteral("[{\"id\":\"ssh\"}]\n"));
    }

    void changing_the_experience_runs_set_as_the_person_with_no_password_box()
    {
        ChoiceStore store(choices(), extras(), elevate("exit 0"), QStringLiteral("/nonexistent-eye"), experience("exit 0"));
        store.change("experience", "unix-like");
        QTRY_COMPARE(store.busy(), QString());
        QVERIFY2(said("experienced").contains("set unix-like"), said("experienced"));
        QVERIFY2(said("ran").isEmpty(), "the elevation program must not be asked for a personal choice");
        QCOMPARE(store.error(), QString());
    }

    void a_personal_change_that_fails_says_not_changed()
    {
        ChoiceStore store(choices(), extras(), elevate("exit 0"), QStringLiteral("/nonexistent-eye"), experience("echo 'error: not an experience' >&2; exit 2"));
        store.change("experience", "pink");
        QTRY_COMPARE(store.busy(), QString());
        QCOMPARE(store.errorId(), QStringLiteral("experience"));
        QCOMPARE(store.error(), QStringLiteral("not an experience"));
    }
    // Settings' friendlier "Your AI" (a follow-up of N-921g): a changed pick makes the person's own earlier pick and its template-made backends file go away
    // (they would beat the new system pick) and opens the Set Up Your AI window; a failed change or another choice does none of that.
    void a_changed_ai_clears_the_persons_old_pick_and_opens_the_setup_window()
    {
        const QString config = m_dir.filePath("cfg");
        QDir().mkpath(config + "/nisse");
        qputenv("XDG_CONFIG_HOME", config.toLocal8Bit());
        auto write = [&](const QString &name, const QByteArray &body) { QFile f(config + "/nisse/" + name); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(body); };
        write("provider", "openai\n");
        write("backends.toml", "# nisse-provider-template: made by the picker\nmain = \"openai\"\n");
        QFile::remove(m_dir.filePath("opened-ai"));
        ChoiceStore store(choices(), extras(), elevate("exit 0"));
        store.setAiOpener(script("opener", "echo \"$@\" >> '" + m_dir.path().toUtf8() + "/opened-ai'"), {QStringLiteral("--claude")});
        store.change("provider", "xai");
        QTRY_COMPARE(store.busy(), QString());
        QTRY_COMPARE(said("opened-ai"), QByteArray("--claude"));
        QVERIFY(!QFile::exists(config + "/nisse/provider"));
        QVERIFY(!QFile::exists(config + "/nisse/backends.toml"));
    }

    // N-928: picking a private network in Settings opens the window that brings it up (it signs in); nothing else is touched
    void a_changed_private_network_opens_the_connect_window()
    {
        QFile::remove(m_dir.filePath("opened-net"));
        ChoiceStore store(choices(), extras(), elevate("exit 0"));
        store.setNetworkOpener(script("netopener", "echo opened >> '" + m_dir.path().toUtf8() + "/opened-net'"), {});
        store.change("private-network", "tailscale");
        QTRY_COMPARE(store.busy(), QString());
        QTRY_COMPARE(said("opened-net"), QByteArray("opened"));
    }

    void a_failed_or_none_private_network_change_opens_nothing()
    {
        QFile::remove(m_dir.filePath("opened-net"));
        {
            ChoiceStore store(choices(), extras(), elevate("echo 'error: refused' >&2; exit 1"));
            store.setNetworkOpener(script("netopener2", "echo opened >> '" + m_dir.path().toUtf8() + "/opened-net'"), {});
            store.change("private-network", "tailscale");
            QTRY_COMPARE(store.busy(), QString());
        }
        {
            ChoiceStore store(choices(), extras(), elevate("exit 0"));
            store.setNetworkOpener(script("netopener2", "echo opened >> '" + m_dir.path().toUtf8() + "/opened-net'"), {});
            store.change("private-network", "none");
            QTRY_COMPARE(store.busy(), QString());
        }
        QTest::qWait(300);
        QVERIFY(!QFile::exists(m_dir.filePath("opened-net")));
    }

    // N-929: the Network Drives part of Settings (Unix-like) opens the Map Network Drive window; the person's own experience says whether Settings offers it
    void the_network_drives_button_opens_the_map_window_and_the_experience_is_the_persons_own()
    {
        QFile::remove(m_dir.filePath("opened-drives"));
        ChoiceStore store(choices("echo '[]'"), extras(), elevate("exit 0"), QStringLiteral("/nonexistent-eye"), experience("[ \"$1\" = status ] && echo unix-like"));
        store.setDriveOpener(script("driveopener", "echo opened >> '" + m_dir.path().toUtf8() + "/opened-drives'"), {});
        QCOMPARE(store.ownExperience(), QString());
        store.refresh();
        QTRY_COMPARE(store.ownExperience(), QStringLiteral("unix-like"));
        store.openNetworkDrives();
        QTRY_COMPARE(said("opened-drives"), QByteArray("opened"));
    }

    void a_backends_file_the_person_wrote_is_kept_when_the_ai_changes()
    {
        const QString config = m_dir.filePath("cfg2");
        QDir().mkpath(config + "/nisse");
        qputenv("XDG_CONFIG_HOME", config.toLocal8Bit());
        QFile f(config + "/nisse/backends.toml");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("main = \"max\"\n");
        f.close();
        ChoiceStore store(choices(), extras(), elevate("exit 0"));
        store.setAiOpener(script("opener2", "exit 0"), {});
        store.change("provider", "xai");
        QTRY_COMPARE(store.busy(), QString());
        QVERIFY(QFile::exists(config + "/nisse/backends.toml"));
    }

    void a_failed_ai_change_or_another_choice_opens_nothing_and_clears_nothing()
    {
        const QString config = m_dir.filePath("cfg3");
        QDir().mkpath(config + "/nisse");
        qputenv("XDG_CONFIG_HOME", config.toLocal8Bit());
        QFile f(config + "/nisse/provider");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("openai\n");
        f.close();
        QFile::remove(m_dir.filePath("opened-ai"));
        {
            ChoiceStore store(choices(), extras(), elevate("echo 'error: refused' >&2; exit 1"));
            store.setAiOpener(script("opener3", "echo opened >> '" + m_dir.path().toUtf8() + "/opened-ai'"), {});
            store.change("provider", "xai");
            QTRY_COMPARE(store.busy(), QString());
        }
        {
            ChoiceStore store(choices(), extras(), elevate("exit 0"));
            store.setAiOpener(script("opener3", "echo opened >> '" + m_dir.path().toUtf8() + "/opened-ai'"), {});
            store.change("ssh", "true");
            QTRY_COMPARE(store.busy(), QString());
        }
        QTest::qWait(300);
        QVERIFY(!QFile::exists(m_dir.filePath("opened-ai")));
        QVERIFY(QFile::exists(config + "/nisse/provider"));
    }
};

QTEST_GUILESS_MAIN(TstChoiceStore)
#include "tst_choicestore.moc"
