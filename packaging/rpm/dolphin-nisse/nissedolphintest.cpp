/*
    SPDX-FileCopyrightText: 2026 nisse
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// N-925l: Dolphin's window title, tab tooltips and history entries say Windows-style paths for a person in nisse's Windows-like experience; for everyone
// else nothing changes. The experience is read once by libnisse-pathview, so it is set before the application starts; a second run of the same binary with
// NISSE_TEST_UNIX_LIKE set checks the Unix-like side.
#include "dolphin_generalsettings.h"
#include "dolphinmainwindow.h"
#include "dolphintabwidget.h"
#include "dolphinviewcontainer.h"

#include <KLocalizedString>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>

class NisseDolphinTest : public QObject
{
    Q_OBJECT
    static bool unixLike() { return qEnvironmentVariableIsSet("NISSE_TEST_UNIX_LIKE"); }
    QString documents() const { return QDir::homePath() + QStringLiteral("/Documents"); }
    QString shown() const { return unixLike() ? documents() : QStringLiteral("C:\\Users\\me\\Documents"); }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        KLocalizedString::setApplicationDomain({"dolphin"});
        QDir().mkpath(documents());
        GeneralSettings::self()->setShowFullPathInTitlebar(true);
    }

    void theWindowTitleShowsTheFullPathTheWayThePersonReadsIt()
    {
        DolphinMainWindow window;
        window.openDirectories({QUrl::fromLocalFile(documents())}, false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(window.windowTitle(), shown());
    }

    void theTabTooltipShowsTheSamePathAfterGoingToAnotherFolder()
    {
        QDir().mkpath(QDir::homePath() + QStringLiteral("/Music"));
        DolphinMainWindow window;
        window.openDirectories({QUrl::fromLocalFile(documents())}, false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *tabs = window.findChild<DolphinTabWidget *>();
        QVERIFY(tabs);
        window.activeViewContainer()->setUrl(QUrl::fromLocalFile(QDir::homePath() + QStringLiteral("/Music")));
        const QString music = unixLike() ? QDir::homePath() + QStringLiteral("/Music") : QStringLiteral("C:\\Users\\me\\Music");
        QTRY_COMPARE(tabs->tabBar()->tabToolTip(0), music);
    }
};

int main(int argc, char **argv)
{
    QTemporaryDir homeParent;
    QDir().mkpath(homeParent.path() + QStringLiteral("/me"));
    qputenv("HOME", (homeParent.path() + QStringLiteral("/me")).toLocal8Bit());
    QTemporaryDir state;
    qputenv("XDG_CONFIG_HOME", (state.path() + QStringLiteral("/config")).toLocal8Bit());
    QDir().mkpath(state.path() + QStringLiteral("/config/nisse"));
    {
        QFile f(state.path() + QStringLiteral("/config/nisse/experience"));
        if (!f.open(QIODevice::WriteOnly))
            return 1;
        f.write(qEnvironmentVariableIsSet("NISSE_TEST_UNIX_LIKE") ? "unix-like\n" : "windows-like\n");
    }
    QApplication app(argc, argv);
    NisseDolphinTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "nissedolphintest.moc"
