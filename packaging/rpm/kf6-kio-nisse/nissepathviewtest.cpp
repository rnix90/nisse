/*
    SPDX-FileCopyrightText: 2026 nisse
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// N-925k: the folder bar and the location combo box say Windows-style paths for a person in nisse's Windows-like experience, and take them back as real ones; for
// everyone else nothing changes. The experience and the drives are set before the application starts (pathview reads them once), so a Unix-like check runs
// in a second process (see the NISSE_TEST_UNIX_LIKE switch in main).
#include <QApplication>
#include <QLabel>
#include <kpropertiesdialog.h>
#include <QDir>
#include <QFile>
#include <QPushButton>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTestWidgets>

#include "kurlcombobox.h"
#include "kurlnavigator.h"

class NissePathViewTest : public QObject
{
    Q_OBJECT
    static bool unixLike() { return qEnvironmentVariableIsSet("NISSE_TEST_UNIX_LIKE"); }

private Q_SLOTS:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void theEditFieldShowsTheWindowsPath()
    {
        KUrlNavigator navigator(nullptr, QUrl::fromLocalFile(QDir::homePath() + QStringLiteral("/Documents")), nullptr);
        navigator.setUrlEditable(true);
        const QString shown = navigator.editor()->currentText();
        if (unixLike())
            QCOMPARE(shown, QDir::homePath() + QStringLiteral("/Documents/"));
        else
            QCOMPARE(shown, QStringLiteral("C:\\Users\\me\\Documents\\"));
    }

    void anotherDrivesPathGetsItsLetter()
    {
        KUrlNavigator navigator(nullptr, QUrl::fromLocalFile(qEnvironmentVariable("NISSE_TEST_MOUNT") + QStringLiteral("/Photos")), nullptr);
        navigator.setUrlEditable(true);
        if (unixLike())
            QVERIFY(navigator.editor()->currentText().startsWith(qEnvironmentVariable("NISSE_TEST_MOUNT")));
        else
            QCOMPARE(navigator.editor()->currentText(), QStringLiteral("D:\\Photos\\"));
    }

    void aTypedWindowsPathIsTheRealOneInTheUncommittedUrl()
    {
        KUrlNavigator navigator(nullptr, QUrl::fromLocalFile(QDir::tempPath()), nullptr);
        navigator.setUrlEditable(true);
        navigator.editor()->setEditText(QStringLiteral("C:\\Users\\me\\Documents"));
        if (unixLike())
            QVERIFY(!navigator.uncommittedUrl().toLocalFile().startsWith(QDir::homePath() + QStringLiteral("/Documents")));
        else
            QCOMPARE(navigator.uncommittedUrl().toLocalFile(), QDir::homePath() + QStringLiteral("/Documents"));
    }

    void aTypedDriveLetterOpensItsMountWhenEnterIsPressed()
    {
        const QString mount = qEnvironmentVariable("NISSE_TEST_MOUNT");
        KUrlNavigator navigator(nullptr, QUrl::fromLocalFile(QDir::tempPath()), nullptr);
        navigator.setUrlEditable(true);
        navigator.editor()->setEditText(QStringLiteral("D:\\"));
        Q_EMIT navigator.editor()->returnPressed(QStringLiteral("D:\\"));
        if (unixLike())
            return;
        QTRY_COMPARE(QDir::cleanPath(navigator.locationUrl().toLocalFile()), mount);
    }

    void theBreadcrumbsNameTheRootAndTheUsersFolder()
    {
        KUrlNavigator navigator(nullptr, QUrl::fromLocalFile(QStringLiteral("/home/me/Documents")), nullptr);
        navigator.setShowFullPath(true);
        navigator.resize(900, 40);
        navigator.show();
        QStringList labels;
        const auto buttons = navigator.findChildren<QPushButton *>();
        for (const QPushButton *b : buttons)
            labels << b->text();
        if (unixLike()) {
            QVERIFY(labels.contains(QStringLiteral("home")));
            QVERIFY(!labels.contains(QStringLiteral("Users")));
        } else {
            QVERIFY2(labels.contains(QStringLiteral("Users")), qPrintable(labels.join(QLatin1Char('|'))));
            QVERIFY2(labels.contains(QStringLiteral("C:")), qPrintable(labels.join(QLatin1Char('|'))));
            QVERIFY(!labels.contains(QStringLiteral("home")));
        }
    }

    void thePropertiesDialogNamesTheLocationTheWayThePersonReadsIt()
    {
        QDir().mkpath(QDir::homePath() + QStringLiteral("/Documents"));
        QFile file(QDir::homePath() + QStringLiteral("/Documents/note.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x");
        file.close();
        KPropertiesDialog dialog(QUrl::fromLocalFile(file.fileName()));
        dialog.show();
        const QLabel *label = dialog.findChild<QLabel *>(QStringLiteral("locationLabel"));
        QVERIFY(label);
        if (unixLike())
            QCOMPARE(label->text(), QDir::homePath() + QStringLiteral("/Documents"));
        else
            QCOMPARE(label->text(), QStringLiteral("C:\\Users\\me\\Documents"));
    }

    void theComboBoxGivesBackRealUrls()
    {
        KUrlComboBox combo(KUrlComboBox::Directories, true, nullptr);
        combo.setUrl(QUrl::fromLocalFile(QDir::homePath() + QStringLiteral("/Documents")));
        combo.addDefaultUrl(QUrl::fromLocalFile(QDir::homePath()));
        combo.setUrls(QStringList{QUrl::fromLocalFile(QDir::homePath() + QStringLiteral("/Music")).toString()});
        const QStringList urls = combo.urls();
        // a directory combo box keeps the trailing slash
        QCOMPARE(urls, QStringList{QUrl::fromLocalFile(QDir::homePath() + QStringLiteral("/Music/")).toString()});
    }
};

int main(int argc, char **argv)
{
    // the person's experience and drives, read once by libnisse-pathview: set up before anything asks
    QTemporaryDir state;
    QTemporaryDir mount;
    // a real folder called "me" is the home folder, so Qt and KDE can write their settings there; /home/me is how the paths below are said
    QTemporaryDir homeParent;
    QDir().mkpath(homeParent.path() + QStringLiteral("/me"));
    qputenv("HOME", (homeParent.path() + QStringLiteral("/me")).toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (state.path() + QStringLiteral("/config")).toLocal8Bit());
    QDir().mkpath(state.path() + QStringLiteral("/config/nisse"));
    {
        QFile f(state.path() + QStringLiteral("/config/nisse/experience"));
        if (!f.open(QIODevice::WriteOnly))
            return 1;
        f.write(qEnvironmentVariableIsSet("NISSE_TEST_UNIX_LIKE") ? "unix-like\n" : "windows-like\n");
    }
    QFile drives(state.path() + QStringLiteral("/drives"));
    if (!drives.open(QIODevice::WriteOnly))
        return 1;
    drives.write("#!/bin/sh\nprintf 'C: Local Disk (C:) /\\nD: Data (D:) %s\\n' \"$NISSE_TEST_MOUNT\"\n");
    drives.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    drives.close();
    qputenv("NISSE_TEST_MOUNT", mount.path().toLocal8Bit());
    qputenv("NISSE_PATHVIEW_DRIVES", drives.fileName().toLocal8Bit());
    QApplication app(argc, argv);
    NissePathViewTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "nissepathviewtest.moc"
