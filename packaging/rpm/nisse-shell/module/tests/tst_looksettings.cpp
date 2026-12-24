// SPDX-License-Identifier: GPL-2.0-or-later
// N-940g: the look file of the AI Native shell (level 2 of Change This). One small JSON file says which of Applications and Actions comes first, their width shares, the text
// size, the spacing and the accent color. Numbers out of range are brought into range; anything that is not understood makes the whole file unused, with a reason in problem(),
// so the shell can report a load failure and the old version comes back.
#include "LookSettings.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

static void put(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(text);
}

class LookSettingsTest : public QObject
{
    Q_OBJECT

    static void expectDefaults(const LookSettings &l)
    {
        QCOMPARE(l.order(), QStringList({"applications", "actions"}));
        QCOMPARE(l.applicationsShare(), 1.0);
        QCOMPARE(l.actionsShare(), 1.0);
        QCOMPARE(l.textScale(), 1.0);
        QCOMPARE(l.gapFactor(), 1.0);
        QCOMPARE(l.spacing(), QString("normal"));
        QCOMPARE(l.accent(), QColor("#e0623f"));
        QCOMPARE(l.accentHover(), QColor("#e37353"));
        QCOMPARE(l.accentPressed(), QColor("#bd573c"));
        QCOMPARE(l.accentText(), QColor("#f28463"));
    }

private slots:
    void withoutAFileTheShippedLookStays()
    {
        QTemporaryDir t;
        LookSettings l;
        l.setPath(t.path() + "/none/look.json");
        expectDefaults(l);
        QVERIFY(l.problem().isEmpty());
    }

    void aValidFileIsApplied()
    {
        QTemporaryDir t;
        put(t.path() + "/look.json",
            "{\"order\":[\"actions\",\"applications\"],\"applicationsShare\":0.7,\"actionsShare\":1.4,\"textScale\":1.2,\"spacing\":\"roomy\",\"accent\":\"#4fa3d9\"}");
        LookSettings l;
        l.setPath(t.path() + "/look.json");
        QVERIFY2(l.problem().isEmpty(), qPrintable(l.problem()));
        QCOMPARE(l.order(), QStringList({"actions", "applications"}));
        QCOMPARE(l.applicationsShare(), 0.7);
        QCOMPARE(l.actionsShare(), 1.4);
        QCOMPARE(l.textScale(), 1.2);
        QCOMPARE(l.spacing(), QString("roomy"));
        QVERIFY(l.gapFactor() > 1.0);
        QCOMPARE(l.accent(), QColor("#4fa3d9"));
        QVERIFY2(l.accentHover().lightnessF() > l.accent().lightnessF(), "hover is lighter");
        QVERIFY2(l.accentPressed().lightnessF() < l.accent().lightnessF(), "pressed is darker");
    }

    void aPartialFileChangesOnlyWhatItSays()
    {
        QTemporaryDir t;
        put(t.path() + "/look.json", "{\"textScale\":1.1}");
        LookSettings l;
        l.setPath(t.path() + "/look.json");
        QVERIFY(l.problem().isEmpty());
        QCOMPARE(l.textScale(), 1.1);
        QCOMPARE(l.order(), QStringList({"applications", "actions"}));
        QCOMPARE(l.accent(), QColor("#e0623f"));
    }

    void numbersOutOfRangeAreBroughtIn()
    {
        QTemporaryDir t;
        put(t.path() + "/look.json", "{\"applicationsShare\":0.1,\"actionsShare\":9,\"textScale\":3}");
        LookSettings l;
        l.setPath(t.path() + "/look.json");
        QVERIFY(l.problem().isEmpty());
        QCOMPARE(l.applicationsShare(), 0.5);
        QCOMPARE(l.actionsShare(), 2.0);
        QCOMPARE(l.textScale(), 1.5);
        put(t.path() + "/look.json", "{\"textScale\":0.2}");
        l.reload();
        QCOMPARE(l.textScale(), 0.8);
    }

    void aFileThatIsNotUnderstoodIsNotUsedAtAll()
    {
        const QList<QByteArray> bad = {
            "not json at all",
            "[1,2,3]",
            "{\"order\":[\"actions\"]}",
            "{\"order\":[\"actions\",\"actions\"]}",
            "{\"order\":[\"actions\",\"activations\"]}",
            "{\"order\":\"actions\"}",
            "{\"spacing\":\"huge\"}",
            "{\"textScale\":\"big\"}",
            "{\"applicationsShare\":null}",
            "{\"accent\":\"red\"}",
            "{\"accent\":\"#fff\"}",
            "{\"accent\":\"#101010\"}",   // too dark to show on the dark shell
            "{\"accent\":\"#2244aa\",\"textScale\":1.2}", // too dark for the dark text on buttons: the good field beside it is not used either
        };
        for (const QByteArray &text : bad) {
            QTemporaryDir t;
            put(t.path() + "/look.json", text);
            LookSettings l;
            l.setPath(t.path() + "/look.json");
            QVERIFY2(!l.problem().isEmpty(), text.constData());
            expectDefaults(l);
        }
    }

    void reloadFollowsTheFile()
    {
        QTemporaryDir t;
        const QString file = t.path() + "/look.json";
        LookSettings l;
        l.setPath(file);
        QSignalSpy changed(&l, &LookSettings::changed);
        put(file, "{\"textScale\":1.3}");
        l.reload();
        QCOMPARE(l.textScale(), 1.3);
        QVERIFY(changed.count() >= 1);
        QVERIFY(QFile::remove(file));
        l.reload();
        expectDefaults(l);
        QVERIFY(l.problem().isEmpty());
    }

    void theDefaultPathIsInThePersonsSectionsFolder()
    {
        LookSettings l;
        QVERIFY2(l.path().endsWith("/nisse/shell/sections/layout/look.json"), qPrintable(l.path()));
    }
};

QTEST_MAIN(LookSettingsTest)
#include "tst_looksettings.moc"
