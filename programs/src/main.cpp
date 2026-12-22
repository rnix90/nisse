// SPDX-License-Identifier: GPL-2.0-or-later
// nisse-installed-programs: the Installed Programs window (N-925h). The list and the removals are nisse-programs.
#include "ProgramStore.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("nisse-installed-programs"));
    app.setDesktopFileName(QStringLiteral("nisse-installed-programs"));
    // the program is named in the environment only for tests of the real window
    ProgramStore store(qEnvironmentVariable("NISSE_PROGRAMS_BIN", QStringLiteral("/usr/bin/nisse-programs")));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("programStore"), &store);
    engine.loadFromModule("Nisse.Programs", "Main");
    return engine.rootObjects().isEmpty() ? 1 : app.exec();
}
