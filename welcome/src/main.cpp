// SPDX-License-Identifier: GPL-2.0-or-later
// nisse-welcome: the Claude Code setup window (N-515c) and, later, the welcome tour (N-515).
//   nisse-welcome --tour [--auto]   the welcome tour (N-515); with --auto it opens only at the first login, never on live media
//   nisse-welcome --claude          the AI setup window, opened by hand: for the provider picked at setup (N-921g); Claude Code's own window when that is Claude
//   nisse-welcome --claude --auto   the same, started at login: it opens only if the program is missing or signed out, never on live media
//                                   and never twice (Policy.h)
#include "ClaudeSetup.h"
#include "Policy.h"
#include "ProviderSetup.h"

#include <QClipboard>
#include <QCommandLineParser>
#include <QFile>
#include <QGuiApplication>
#include <QObject>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>

#include <type_traits>

class Helper : public QObject
{
    Q_OBJECT
public:
    Q_INVOKABLE void copy(const QString &text) { QGuiApplication::clipboard()->setText(text); }
    // the tour's Claude page: the setup window is its own program run, so it keeps going when the tour is closed
    Q_INVOKABLE void openClaudeSetup() { QProcess::startDetached(QGuiApplication::applicationFilePath(), {QStringLiteral("--claude")}); }
};

static QString kernelCommandLine()
{
    const QByteArray forced = qgetenv("NISSE_CMDLINE");
    if (!forced.isEmpty()) {
        return QString::fromLocal8Bit(forced);
    }
    QFile f(QStringLiteral("/proc/cmdline"));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("nisse-welcome"));

    QCommandLineParser parser;
    QCommandLineOption claude(QStringLiteral("claude"), QStringLiteral("Open the Claude Code setup window."));
    QCommandLineOption pick(QStringLiteral("pick"), QStringLiteral("Start with the list of AIs to pick from."));
    QCommandLineOption tour(QStringLiteral("tour"), QStringLiteral("Open the welcome tour."));
    QCommandLineOption autoStart(QStringLiteral("auto"), QStringLiteral("Started at login: open only when wanted."));
    parser.addOption(claude);
    parser.addOption(pick);
    parser.addOption(tour);
    parser.addOption(autoStart);
    parser.addHelpOption();
    parser.process(app);

    // the desktop file name is what the taskbar matches the window to, so the window shows its launcher's icon (N-516b)
    QGuiApplication::setDesktopFileName(parser.isSet(tour) ? QStringLiteral("nisse-welcome-tour") : QStringLiteral("nisse-claude-setup"));
    if (!parser.isSet(claude) && !parser.isSet(tour)) {
        parser.showHelp(1);
    }
    ClaudeSetup setup;
    ProviderSetup providerSetup;
    // Claude has its own window and checks; every other pick (N-921g) goes through ProviderSetup
    const bool otherProvider = providerSetup.provider() != QLatin1String("claude");
    Helper helper;
    const bool automatic = parser.isSet(autoStart);
    const QString stateDir = Policy::stateDir();
    const QString cmdline = kernelCommandLine();

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("claudeSetup"), &setup);
    engine.rootContext()->setContextProperty(QStringLiteral("providerSetup"), &providerSetup);
    // the picker first (the live session has no setup page); never from the login check, which is only for a pick already made
    engine.rootContext()->setContextProperty(QStringLiteral("pickerMode"), parser.isSet(pick) && !parser.isSet(autoStart));
    engine.rootContext()->setContextProperty(QStringLiteral("helper"), &helper);
    engine.rootContext()->setContextProperty(QStringLiteral("liveSession"), Policy::isLive(cmdline));
    // a window that exists but is not shown yet, so the automatic mode can look first
    engine.rootContext()->setContextProperty(QStringLiteral("showOnStart"), !automatic);
    engine.loadFromModule("Nisse.Welcome", parser.isSet(tour) ? "Tour" : "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    QObject *window = engine.rootObjects().constFirst();

    if (parser.isSet(tour)) {
        // the tour needs no Claude check: it opens, once, when it is wanted
        if (automatic) {
            if (!Policy::tourWanted(cmdline, stateDir)) {
                return 0;
            }
            Policy::markTourShown(stateDir, Policy::bootId());
            window->setProperty("visible", true);
        }
        return app.exec();
    }

    if (automatic) {
        if (Policy::isLive(cmdline) || Policy::dismissed(stateDir)) {
            return 0;
        }
        // the same decision for whichever object does the checking: wait until it is not busy, then open or quit, once
        auto decide = [&](auto &checker) {
            using T = std::remove_reference_t<decltype(checker)>;
            QObject::connect(&checker, &T::stateChanged, &app, [&] {
                if (checker.busy()) {
                    return;
                }
                if (Policy::openAtLogin(cmdline, stateDir, checker.state(), Policy::bootId())) {
                    Policy::markDismissed(stateDir);
                    window->setProperty("visible", true);
                } else {
                    app.quit();
                }
                QObject::disconnect(&checker, &T::stateChanged, nullptr, nullptr);
            });
        };
        if (otherProvider) {
            decide(providerSetup);
        } else {
            decide(setup);
        }
    }
    if (otherProvider) {
        providerSetup.refresh();
    } else {
        setup.refresh();
    }
    return app.exec();
}

#include "main.moc"
