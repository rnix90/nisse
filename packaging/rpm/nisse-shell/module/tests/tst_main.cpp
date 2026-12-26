// SPDX-License-Identifier: GPL-2.0-or-later
// The QML tests of the AI Native shell's columns and default widgets (N-940): the real Nisse.Shell module and the real widget files, with a stand-in for the daemon.
#include "FakeChangeSource.h"
#include "FakeEntrySource.h"
#include "FakeInboxSource.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QtQuickTest>

class Setup : public QObject
{
    Q_OBJECT
public:
    FakeInboxSource source;
    FakeChangeSource change;
    FakeEntrySource entries;
public slots:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->addImportPath(QStringLiteral(NISSE_QML_BUILD_DIR));
        engine->rootContext()->setContextProperty(QStringLiteral("fakeSource"), &source);
        engine->rootContext()->setContextProperty(QStringLiteral("fakeChange"), &change);
        engine->rootContext()->setContextProperty(QStringLiteral("fakeEntries"), &entries);
        engine->rootContext()->setContextProperty(QStringLiteral("pictureDir"), qEnvironmentVariable("NISSE_PICTURES"));
        engine->rootContext()->setContextProperty(QStringLiteral("badWidgetsDir"), QStringLiteral(NISSE_TEST_DIR "/fixtures/widgets-bad"));
        engine->rootContext()->setContextProperty(QStringLiteral("fixtureApps"), QStringLiteral(NISSE_TEST_DIR "/fixtures/apps"));
        engine->rootContext()->setContextProperty(QStringLiteral("lookDir"), QStringLiteral(NISSE_TEST_DIR "/fixtures/look"));
        engine->rootContext()->setContextProperty(QStringLiteral("widgetsDir"), QStringLiteral(NISSE_WIDGETS_DIR));
    }
};

QUICK_TEST_MAIN_WITH_SETUP(widgets, Setup)
#include "tst_main.moc"
