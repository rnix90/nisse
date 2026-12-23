// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 8: the Actions column's widgets are folders with a manifest. A bad one is skipped with a reason; the rest still show.
#include "WidgetLoader.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

static void widget(const QDir &root, const QString &folder, const QString &manifest, bool withMain = true)
{
    QVERIFY(root.mkpath(folder));
    QFile m(root.filePath(folder + "/manifest.json"));
    QVERIFY(m.open(QIODevice::WriteOnly));
    m.write(manifest.toUtf8());
    if (withMain) {
        QFile q(root.filePath(folder + "/Widget.qml"));
        QVERIFY(q.open(QIODevice::WriteOnly));
        q.write("import QtQuick\nItem {}\n");
    }
}

static QString manifest(const QString &id, const QString &title, int order, bool on = true, const QString &main = "Widget.qml")
{
    return QString("{\"id\":\"%1\",\"title\":\"%2\",\"order\":%3,\"enabledByDefault\":%4,\"main\":\"%5\"}").arg(id, title).arg(order).arg(on ? "true" : "false", main);
}

class WidgetLoaderTest : public QObject
{
    Q_OBJECT
private slots:
    void widgetsComeBackOrderedByOrderThenId()
    {
        QTemporaryDir t;
        QDir d(t.path());
        widget(d, "todo", manifest("todo", "To-Do", 20));
        widget(d, "new-messages", manifest("new-messages", "New Messages", 10));
        widget(d, "automations", manifest("automations", "Automations", 20, false));
        WidgetLoader l;
        l.setDirectories({t.path()});
        const auto list = l.widgets();
        QCOMPARE(list.size(), 3);
        QCOMPARE(list[0].toMap()["id"].toString(), QString("new-messages"));
        QCOMPARE(list[1].toMap()["id"].toString(), QString("automations"));
        QCOMPARE(list[2].toMap()["id"].toString(), QString("todo"));
        QCOMPARE(list[0].toMap()["title"].toString(), QString("New Messages"));
        QCOMPARE(list[1].toMap()["enabledByDefault"].toBool(), false);
        QVERIFY(list[0].toMap()["main"].toString().startsWith("file://"));
        QVERIFY(list[0].toMap()["main"].toString().endsWith("/new-messages/Widget.qml"));
        QVERIFY(l.problems().isEmpty());
    }

    void aBadManifestIsSkippedWithAReasonAndTheRestStillShow()
    {
        QTemporaryDir t;
        QDir d(t.path());
        widget(d, "good", manifest("good", "Good", 1));
        widget(d, "notjson", "this is not json");
        widget(d, "noid", "{\"title\":\"No Id\",\"main\":\"Widget.qml\"}");
        widget(d, "badid", manifest("Bad Id!", "Bad", 2));
        widget(d, "nomain", manifest("nomain", "No Main", 3), false);
        widget(d, "escape", manifest("escape", "Escape", 4, true, "../../etc/passwd"));
        WidgetLoader l;
        l.setDirectories({t.path()});
        QCOMPARE(l.widgets().size(), 1);
        QCOMPARE(l.widgets()[0].toMap()["id"].toString(), QString("good"));
        QCOMPARE(l.problems().size(), 5);
        for (const QString &p : l.problems())
            QVERIFY2(p.contains(":"), qPrintable(p)); // every reason names its folder
    }

    void aSecondWidgetWithTheSameIdInOneFolderIsSkipped()
    {
        QTemporaryDir t;
        QDir d(t.path());
        widget(d, "one", manifest("same", "First", 1));
        widget(d, "two", manifest("same", "Second", 2));
        WidgetLoader l;
        l.setDirectories({t.path()});
        QCOMPARE(l.widgets().size(), 1);
        QCOMPARE(l.problems().size(), 1);
        QVERIFY(l.problems()[0].contains("same"));
    }

    void aPersonsWidgetWithAShippedIdReplacesTheShippedOneWithoutAComplaint()
    {
        QTemporaryDir shipped, person;
        widget(QDir(shipped.path()), "todo", manifest("todo", "To-Do", 20));
        widget(QDir(person.path()), "mine", manifest("todo", "My To-Do", 20));
        WidgetLoader l;
        l.setDirectories({shipped.path(), person.path()}); // later folders win
        QCOMPARE(l.widgets().size(), 1);
        QCOMPARE(l.widgets()[0].toMap()["title"].toString(), QString("My To-Do"));
        QVERIFY(l.problems().isEmpty());
    }

    void missingFoldersAreFine()
    {
        WidgetLoader l;
        l.setDirectories({"/nonexistent/a", "/nonexistent/b"});
        QVERIFY(l.widgets().isEmpty());
        QVERIFY(l.problems().isEmpty());
    }

    void reloadSeesAWidgetAddedLater()
    {
        QTemporaryDir t;
        WidgetLoader l;
        l.setDirectories({t.path()});
        QVERIFY(l.widgets().isEmpty());
        widget(QDir(t.path()), "late", manifest("late", "Late", 1));
        l.reload();
        QCOMPARE(l.widgets().size(), 1);
    }
};

QTEST_GUILESS_MAIN(WidgetLoaderTest)
#include "tst_widgetloader.moc"
