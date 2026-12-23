// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 8: the Applications column's list. Desktop files in a scratch folder; no menu service, no compositor.
#include "AppsModel.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

static void desktop(const QDir &dir, const QString &file, const QString &body)
{
    QFile f(dir.filePath(file));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(("[Desktop Entry]\nType=Application\nExec=true\n" + body).toUtf8());
}

class AppsModelTest : public QObject
{
    Q_OBJECT
private slots:
    void listsDisplayableAppsSortedByNameIgnoringCase()
    {
        QTemporaryDir t;
        QDir d(t.path());
        desktop(d, "b.desktop", "Name=zebra viewer\nIcon=zebra\n");
        desktop(d, "a.desktop", "Name=Alpha Editor\nIcon=alpha\n");
        desktop(d, "c.desktop", "Name=Mail\nIcon=mail\n");
        AppsModel m;
        m.setDirectories({t.path()});
        QCOMPARE(m.rowCount(), 3);
        QCOMPARE(m.data(m.index(0), AppsModel::NameRole).toString(), QString("Alpha Editor"));
        QCOMPARE(m.data(m.index(1), AppsModel::NameRole).toString(), QString("Mail"));
        QCOMPARE(m.data(m.index(2), AppsModel::NameRole).toString(), QString("zebra viewer"));
        QCOMPARE(m.data(m.index(0), AppsModel::IconRole).toString(), QString("alpha"));
        QCOMPARE(m.data(m.index(0), AppsModel::DesktopIdRole).toString(), QString("a.desktop"));
    }

    void leavesOutWhatIsNotAnApplicationMenuEntry()
    {
        QTemporaryDir t;
        QDir d(t.path());
        desktop(d, "shown.desktop", "Name=Shown\n");
        desktop(d, "nodisplay.desktop", "Name=Hidden Helper\nNoDisplay=true\n");
        desktop(d, "hidden.desktop", "Name=Deleted\nHidden=true\n");
        desktop(d, "gnome.desktop", "Name=Gnome Only\nOnlyShowIn=GNOME;\n");
        desktop(d, "notkde.desktop", "Name=Not Here\nNotShowIn=KDE;\n");
        desktop(d, "kde.desktop", "Name=Kde Only\nOnlyShowIn=KDE;\n");
        QFile link(d.filePath("link.desktop"));
        QVERIFY(link.open(QIODevice::WriteOnly));
        link.write("[Desktop Entry]\nType=Link\nName=A Link\nURL=http://example.invalid\n");
        link.close();
        QFile junk(d.filePath("broken.desktop"));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write("not a desktop file at all");
        junk.close();
        AppsModel m;
        m.setDirectories({t.path()});
        QStringList names;
        for (int i = 0; i < m.rowCount(); ++i)
            names << m.data(m.index(i), AppsModel::NameRole).toString();
        QCOMPARE(names, QStringList({"Kde Only", "Shown"}));
    }

    void anEarlierFolderWinsForTheSameDesktopId()
    {
        QTemporaryDir person, system;
        desktop(QDir(person.path()), "x.desktop", "Name=Person's X\n");
        desktop(QDir(system.path()), "x.desktop", "Name=System X\n");
        AppsModel m;
        m.setDirectories({person.path(), system.path()});
        QCOMPARE(m.rowCount(), 1);
        QCOMPARE(m.data(m.index(0), AppsModel::NameRole).toString(), QString("Person's X"));
    }

    void theFilterNarrowsTheListByNameOrGenericNameIgnoringCase()
    {
        QTemporaryDir t;
        QDir d(t.path());
        desktop(d, "a.desktop", "Name=Firefox\nGenericName=Web Browser\n");
        desktop(d, "b.desktop", "Name=Konsole\nGenericName=Terminal\n");
        desktop(d, "c.desktop", "Name=Dolphin\nGenericName=File Manager\n");
        AppsModel m;
        m.setDirectories({t.path()});
        QSignalSpy count(&m, &AppsModel::countChanged);
        m.setFilter("BROWS");
        QCOMPARE(m.rowCount(), 1);
        QCOMPARE(m.data(m.index(0), AppsModel::NameRole).toString(), QString("Firefox"));
        QCOMPARE(count.count(), 1);
        m.setFilter("o");
        QCOMPARE(m.rowCount(), 3); // Firefox, Konsole and Dolphin all contain an o
        m.setFilter("zzz");
        QCOMPARE(m.rowCount(), 0);
        m.setFilter("");
        QCOMPARE(m.rowCount(), 3);
    }

    void noFoldersMeansAnEmptyListNotACrash()
    {
        AppsModel m;
        m.setDirectories({"/nonexistent/nisse"});
        QCOMPARE(m.rowCount(), 0);
        QCOMPARE(m.launchCommand(0), QStringList());
    }

    void launchingUsesGioOnTheDesktopFile()
    {
        QTemporaryDir t;
        desktop(QDir(t.path()), "a.desktop", "Name=Alpha\n");
        AppsModel m;
        m.setDirectories({t.path()});
        QCOMPARE(m.launchCommand(0), QStringList({"gio", "launch", QDir(t.path()).filePath("a.desktop")}));
        QCOMPARE(m.launchCommand(5), QStringList()); // no such row
    }

    // View and Respond on a message start (or raise) the app the notification came from, which only gives its name.
    void anAppIsFoundByTheNameANotificationGives()
    {
        QTemporaryDir t;
        QDir d(t.path());
        desktop(d, "com.microsoft.teams.desktop", "Name=Microsoft Teams\n");
        desktop(d, "org.kde.kmail2.desktop", "Name=KMail\n");
        desktop(d, "thunderbird.desktop", "Name=Thunderbird Mail\n");
        desktop(d, "other.desktop", "Name=Other\n");
        AppsModel m;
        m.setDirectories({t.path()});
        m.setFilter("zzz"); // the lookup is over every app, not over what is shown
        QCOMPARE(m.launchCommandByName("KMail").last(), d.filePath("org.kde.kmail2.desktop"));
        QCOMPARE(m.launchCommandByName("kmail").last(), d.filePath("org.kde.kmail2.desktop"));
        QCOMPARE(m.launchCommandByName("Teams").last(), d.filePath("com.microsoft.teams.desktop"));
        QCOMPARE(m.launchCommandByName("thunderbird").last(), d.filePath("thunderbird.desktop"));
        QCOMPARE(m.launchCommandByName("Nothing Like It"), QStringList());
        QCOMPARE(m.launchCommandByName(""), QStringList());
        QCOMPARE(m.launchCommandByName("o"), QStringList()); // a one-letter name matches nothing by accident
    }
};

QTEST_GUILESS_MAIN(AppsModelTest)
#include "tst_appsmodel.moc"
