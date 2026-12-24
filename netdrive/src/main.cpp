// SPDX-License-Identifier: GPL-2.0-or-later
// nisse-netdrive: the Map Network Drive window (N-901q part 2). The list, the mapping and the disconnecting are nisse-mounts.
#include "MountStore.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("nisse-netdrive"));
    app.setDesktopFileName(QStringLiteral("nisse-netdrive"));
    // the program is named in the environment only for tests of the real window
    MountStore store(qEnvironmentVariable("NISSE_MOUNTS_BIN", QStringLiteral("/usr/bin/nisse-mounts")));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("mountStore"), &store);
    engine.loadFromModule("Nisse.NetDrive", "Main");
    return engine.rootObjects().isEmpty() ? 1 : app.exec();
}
