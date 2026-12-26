// SPDX-License-Identifier: GPL-2.0-or-later
#include "DaemonClient.h"
#include "ChoiceStore.h"
#include "WindowsPaths.h"
#include "SecretStore.h"
#include "LauncherBadge.h"
#include "LayerShellDock.h"
#include "PanelService.h"
#include "AiSetup.h"
#include "Sidebar.h"
#include "TrayCounts.h"
#include "PrivateNetworkWatch.h"
#include "TrayItem.h"
#include "DesktopNotify.h"
#include "IdleReporter.h"
#include "UpdateOffer.h"
#include "MachineExport.h"
#include "TpmUnlock.h"

#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QScreen>
#include <QKeyEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQmlContext>
#include <QMap>
#include <QTextStream>
#include <QTimer>
#include <QStandardPaths>
#include <QSysInfo>
#include <QProcess>
#include <QDateTime>
#include <KIdleTime>
#include <memory>
#include <functional>

// Headless check used by tests/e2e/panel_daemon.sh: one round trip through the daemon, then exit.
static int selfTest(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    DaemonClient client;
    out << "backend: " << client.backendLabel() << Qt::endl;
    out << "authority: " << client.authorityLabel() << Qt::endl;
    const QJsonObject found = QJsonDocument::fromJson(client.searchAudit(QStringLiteral("{\"text\":\"direct ping\"}")).toUtf8()).object();
    out << "audit search: " << found.value(QStringLiteral("total")).toInt() << " match" << Qt::endl;
    out << "usage: "
        << (QJsonDocument::fromJson(client.usageJson().toUtf8()).object().contains(QStringLiteral("max")) ? "available" : "missing")
        << Qt::endl;

    const QString session = client.newSession();
    if (session.isEmpty()) {
        out << "error: no session (is the daemon running?)" << Qt::endl;
        return 3;
    }
    QString reply;
    QObject::connect(&client, &DaemonClient::chunk, &app, [&](const QString &, const QString &text) { reply += text; });
    QObject::connect(&client, &DaemonClient::failed, &app, [&](const QString &, const QString &message) {
        out << "error: " << message << Qt::endl;
        app.exit(1);
    });
    QObject::connect(&client, &DaemonClient::done, &app, [&](const QString &) {
        out << "reply: " << reply << Qt::endl;
        app.exit(0);
    });
    QTimer::singleShot(15000, &app, [&] {
        out << "error: timed out" << Qt::endl;
        app.exit(2);
    });
    client.send(session, QStringLiteral("ping"));
    return app.exec();
}

// Headless check for the approvals view's client side: with desktop notices on (panel in the background), approve the
// first approval that is pending now or arrives, then exit. Used by tests/e2e/panel_daemon.sh.
static int selfTestApprovals(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    DaemonClient client;
    client.enableNotifications([] { return false; });
    LauncherBadge badge;
    QObject::connect(&client, &DaemonClient::pendingCountChanged, &app, [&] { badge.update(client.pendingCount()); });
    bool decided = false;
    auto act = [&] {
        if (decided)
            return;
        const QStringList pending = client.approvals(QStringLiteral("pending"));
        if (pending.isEmpty())
            return;
        decided = true;
        const QString id = QJsonDocument::fromJson(pending.first().toUtf8()).object().value(QStringLiteral("id")).toString();
        const QString error = client.approve(id);
        out << "approved: " << id << Qt::endl;
        out << "error: " << error << Qt::endl;
        // Give the desktop notice, sent on the same event loop, time to leave before exiting.
        QTimer::singleShot(700, &app, [&app, error] { app.exit(error.isEmpty() ? 0 : 1); });
    };
    // decided after the notice has gone: the notifier first asks, without waiting, whether the microphone is in use (up to 2 s,
    // review N-812d), and it sends nothing for an approval decided meanwhile
    QObject::connect(&client, &DaemonClient::approvalChanged, &app, [&](const QString &, const QString &state) {
        if (state == QLatin1String("pending"))
            QTimer::singleShot(2500, &app, act);
    });
    QTimer::singleShot(15000, &app, [&] {
        out << "error: timed out" << Qt::endl;
        app.exit(2);
    });
    out << "listening" << Qt::endl;
    QTimer::singleShot(2500, &app, act);
    return app.exec();
}

// Headless check for the tabs' client side (N-206): three sessions at once through the daemon, a rename, a close, and
// the SessionsChanged signal each of them causes. Used by tests/e2e/panel_daemon.sh.
static int selfTestSessions(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    DaemonClient client;
    int changes = 0;
    QObject::connect(&client, &DaemonClient::sessionsChanged, &app, [&] { ++changes; });
    QStringList ids;
    for (int i = 0; i < 3; ++i)
        ids << client.newSession();
    if (ids.contains(QString())) {
        out << "error: no session (is the daemon running?)" << Qt::endl;
        return 3;
    }
    const auto listing = [&client] {
        QStringList rows;
        for (const QString &line : client.sessions()) {
            const QJsonObject s = QJsonDocument::fromJson(line.toUtf8()).object();
            rows << s.value(QStringLiteral("id")).toString() + QLatin1Char('|') + s.value(QStringLiteral("title")).toString();
        }
        return rows;
    };
    out << "listed: " << (listing().size()) << Qt::endl;
    out << "rename error: " << client.renameSession(ids[1], QStringLiteral("Taxes")) << Qt::endl;
    out << "second: " << listing().value(1) << Qt::endl;

    QMap<QString, QString> replies;
    int finished = 0;
    QObject::connect(&client, &DaemonClient::chunk, &app, [&](const QString &s, const QString &t) { replies[s] += t; });
    QObject::connect(&client, &DaemonClient::done, &app, [&](const QString &) {
        if (++finished == 3)
            app.quit();
    });
    QTimer::singleShot(15000, &app, [&] {
        out << "error: timed out" << Qt::endl;
        app.exit(2);
    });
    for (int i = 0; i < 3; ++i)
        client.send(ids[i], QStringLiteral("ping%1").arg(i));
    const int rc = app.exec();
    if (rc != 0)
        return rc;
    for (int i = 0; i < 3; ++i)
        out << "reply " << i << ": " << replies.value(ids[i]) << Qt::endl;
    out << "close error: " << client.closeSession(ids[2]) << Qt::endl;
    out << "after close: " << listing().size() << Qt::endl;
    out << "unknown close error empty: " << client.closeSession(QStringLiteral("nope")).isEmpty() << Qt::endl;
    // The signals arrive on the event loop: let the last ones in.
    QTimer::singleShot(500, &app, [&app] { app.quit(); });
    app.exec();
    out << "changes: " << changes << Qt::endl;
    return 0;
}

// Headless check for the remote access switch's client side (N-209): switch it on, wait for the daemon to say the
// server is running, switch it off. Used by tests/e2e/panel_daemon.sh with a fake `claude`.
static int selfTestRemote(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    DaemonClient client;
    const auto field = [](const QString &json, const char *name) {
        return QJsonDocument::fromJson(json.toUtf8()).object().value(QLatin1String(name));
    };
    out << "before: " << (field(client.remoteAccess(), "enabled").toBool() ? "on" : "off") << Qt::endl;
    bool seenRunning = false;
    QObject::connect(&client, &DaemonClient::remoteAccessChanged, &app, [&](const QString &json) {
        if (field(json, "running").toBool() && !seenRunning) {
            seenRunning = true;
            app.quit();
        }
    });
    QTimer::singleShot(15000, &app, [&] {
        out << "error: timed out" << Qt::endl;
        app.exit(2);
    });
    const QString error = client.setRemoteAccess(true);
    out << "set on error: " << error << Qt::endl;
    const int rc = app.exec();
    if (rc != 0)
        return rc;
    out << "running: yes" << Qt::endl;
    out << "set off error: " << client.setRemoteAccess(false) << Qt::endl;
    out << "after: " << (field(client.remoteAccess(), "enabled").toBool() ? "on" : "off") << Qt::endl;
    return 0;
}

// Headless check for the kill switch's client side (N-215): engage it as the desktop, see a send refused, release it,
// see a send run. Used by tests/e2e/panel_daemon.sh.
static int selfTestKill(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    DaemonClient client;
    const auto engaged = [&client] {
        return QJsonDocument::fromJson(client.killSwitchJson().toUtf8()).object().value(QStringLiteral("engaged")).toBool();
    };
    const auto by = [&client] {
        return QJsonDocument::fromJson(client.killSwitchJson().toUtf8()).object().value(QStringLiteral("by")).toString();
    };
    out << "before: " << (engaged() ? "engaged" : "released") << Qt::endl;
    const QString session = client.newSession();
    if (session.isEmpty()) {
        out << "error: no session" << Qt::endl;
        return 3;
    }
    out << "engage error: " << client.engageKillSwitch(QStringLiteral("e2e")) << Qt::endl;
    out << "after engage: " << (engaged() ? "engaged" : "released") << " by " << by() << Qt::endl;

    QString failure;
    QString reply;
    QObject::connect(&client, &DaemonClient::failed, &app, [&](const QString &, const QString &m) { failure = m; });
    QObject::connect(&client, &DaemonClient::chunk, &app, [&](const QString &, const QString &t) { reply += t; });
    QObject::connect(&client, &DaemonClient::done, &app, [&](const QString &) { app.quit(); });
    QTimer::singleShot(15000, &app, [&] {
        out << "error: timed out" << Qt::endl;
        app.exit(2);
    });
    client.send(session, QStringLiteral("hello while stopped"));
    int rc = app.exec();
    if (rc != 0)
        return rc;
    out << "refused: " << failure << Qt::endl;
    out << "ran while stopped: " << (reply.isEmpty() ? "no" : "yes") << Qt::endl;

    out << "release error: " << client.releaseKillSwitch() << Qt::endl;
    out << "after release: " << (engaged() ? "engaged" : "released") << Qt::endl;
    failure.clear();
    reply.clear();
    client.send(session, QStringLiteral("ping"));
    rc = app.exec();
    if (rc != 0)
        return rc;
    out << "reply: " << reply << Qt::endl;
    return 0;
}

// Headless check for the settings panel's client side (N-216): read the daemon's config, edit it the way the panel does,
// save it, and read it back. Used by tests/e2e/panel_daemon.sh.
static int selfTestConfig(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    DaemonClient client;
    QJsonObject reply = QJsonDocument::fromJson(client.config().toUtf8()).object();
    if (!reply.contains(QStringLiteral("config"))) {
        out << "error: no config (is the daemon running?)" << Qt::endl;
        return 3;
    }
    out << "source: " << reply.value(QStringLiteral("source")).toString() << Qt::endl;
    QJsonObject config = reply.value(QStringLiteral("config")).toObject();
    out << "authority before: " << config.value(QStringLiteral("authority")).toString() << Qt::endl;
    config.insert(QStringLiteral("authority"), QStringLiteral("supervised"));
    config.insert(QStringLiteral("approval_expiry_secs"), 120);
    out << "save error: " << client.saveConfig(QString::fromUtf8(QJsonDocument(config).toJson(QJsonDocument::Compact))) << Qt::endl;
    out << "authority after: " << client.authorityLabel() << Qt::endl;

    QJsonObject bad = config;
    bad.insert(QStringLiteral("main"), QStringLiteral("ghost"));
    out << "bad save: " << client.saveConfig(QString::fromUtf8(QJsonDocument(bad).toJson(QJsonDocument::Compact))) << Qt::endl;
    reply = QJsonDocument::fromJson(client.config().toUtf8()).object();
    out << "main after bad save: " << reply.value(QStringLiteral("config")).toObject().value(QStringLiteral("main")).toString() << Qt::endl;
    return 0;
}

// Prints what the panel would tell the person about the daemon and about first-boot setup, as it changes (N-218). Runs until
// it is stopped (or 90 seconds). Used by tests/e2e/connection_inner.sh, which stops and starts the daemon around it.
static int selfTestConnection(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    DaemonClient client;
    const auto setup = [&client] { return client.setupText().isEmpty() ? QStringLiteral("(none)") : client.setupText(); };
    out << "start: " << client.connectionState() << " | " << client.connectionText() << Qt::endl;
    QObject::connect(&client, &DaemonClient::connectionChanged, &app, [&] {
        out << "state: " << client.connectionState() << " | " << client.connectionText() << Qt::endl;
    });
    QObject::connect(&client, &DaemonClient::reconnected, &app, [&] { out << "reconnected" << Qt::endl; });
    QObject::connect(&client, &DaemonClient::setupChanged, &app, [&] { out << "setup: " << setup() << Qt::endl; });
    QTimer::singleShot(90000, &app, [&app] { app.quit(); });
    return app.exec();
}

// Headless check for the event log's client side (N-220): one turn through the daemon, then what the panel saw live and
// what the daemon replays for it. Used by tests/e2e/panel_daemon.sh.
static int selfTestEvents(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    DaemonClient client;
    const QString session = client.newSession();
    if (session.isEmpty()) {
        out << "error: no session" << Qt::endl;
        return 3;
    }
    int chunks = 0;
    int dones = 0;
    QObject::connect(&client, &DaemonClient::chunk, &app, [&](const QString &, const QString &) { ++chunks; });
    QObject::connect(&client, &DaemonClient::done, &app, [&](const QString &) {
        ++dones;
        app.quit();
    });
    QTimer::singleShot(15000, &app, [&] {
        out << "error: timed out" << Qt::endl;
        app.exit(2);
    });
    client.send(session, QStringLiteral("ping"));
    const int rc = app.exec();
    if (rc != 0)
        return rc;
    const auto types = [&client, &session](double after) {
        QStringList names;
        const QJsonArray events = QJsonDocument::fromJson(client.eventsSince(session, after).toUtf8()).object().value(QStringLiteral("events")).toArray();
        for (const QJsonValue &e : events)
            names << e.toObject().value(QStringLiteral("type")).toString();
        return names.join(QLatin1Char(','));
    };
    out << "session: " << session << Qt::endl;
    out << "live: " << chunks << " chunk, " << dones << " done" << Qt::endl;
    out << "last seq: " << static_cast<int>(client.lastSeq(session)) << Qt::endl;
    out << "all events: " << types(0) << Qt::endl;
    out << "after 1: " << types(1) << Qt::endl;
    out << "after 3: " << types(3) << Qt::endl;
    return 0;
}

// Debug aid, only with NISSE_PANEL_DEBUG_KEYS=1: logs every key press the application receives and which object got it (used in the
// live check to see whether Escape reaches the sidebar window at all, N-415a).
class KeyLogger : public QObject
{
public:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress)
            qInfo().noquote() << "nisse key press" << static_cast<QKeyEvent *>(event)->key() << "to" << obj->metaObject()->className();
        return false;
    }
};

// Tells the sidebar's rules when the pointer is over the panel's surface (N-415c): a sidebar the pointer opened at the edge slides away once
// the pointer has left both the edge and the panel.
class PointerWatcher : public QObject
{
public:
    explicit PointerWatcher(Sidebar *sidebar) : m_sidebar(sidebar) {}
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Enter)
            m_sidebar->pointerEntered();
        else if (event->type() == QEvent::Leave)
            m_sidebar->pointerLeft();
        else if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TouchBegin)
            m_sidebar->panelPressed();
        return false;
    }

private:
    Sidebar *m_sidebar;
};

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) == "--self-test")
            return selfTest(argc, argv);
        if (QByteArray(argv[i]) == "--self-test-events")
            return selfTestEvents(argc, argv);
        if (QByteArray(argv[i]) == "--self-test-connection")
            return selfTestConnection(argc, argv);
        if (QByteArray(argv[i]) == "--self-test-config")
            return selfTestConfig(argc, argv);
        if (QByteArray(argv[i]) == "--self-test-kill")
            return selfTestKill(argc, argv);
        if (QByteArray(argv[i]) == "--self-test-remote")
            return selfTestRemote(argc, argv);
        if (QByteArray(argv[i]) == "--self-test-sessions")
            return selfTestSessions(argc, argv);
        if (QByteArray(argv[i]) == "--self-test-approvals")
            return selfTestApprovals(argc, argv);
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("nisse-panel"));
    app.setDesktopFileName(QStringLiteral("nisse-panel"));

    // The panel is ONE instance that runs from login and lives at the right screen edge as a sidebar (N-415a). A second launch (the
    // pinned taskbar icon, Meta+N) tells the running one to toggle and exits; the login autostart passes --background. The
    // screenshot options (--page, --demo-badge) and --windowed keep the old normal window and skip all of this.
    const QStringList args = app.arguments().mid(1);
    const bool windowed = args.contains(QStringLiteral("--windowed")) || args.contains(QStringLiteral("--page"))
        || args.contains(QStringLiteral("--demo-badge"));
    // a forced tray state (screenshots, the live check, the tray e2e) is shown beside the running panel, never handed over to it
    const bool demoTray = args.contains(QStringLiteral("--demo-tray"));
    PanelService::Action action;
    action.run = true;
    if (!windowed && !demoTray) {
        action = PanelService::actionFor(args, PanelService::running());
        if (!action.run)
            return PanelService::callRunning(action.method, qEnvironmentVariable("XDG_ACTIVATION_TOKEN")) ? 0 : 1;
    }
    const bool docked = !windowed && LayerShellDock::available();

    constexpr int kSidebarWidth = 420;
    KeyLogger keyLogger;
    if (qEnvironmentVariableIsSet("NISSE_PANEL_DEBUG_KEYS"))
        app.installEventFilter(&keyLogger);
    QQuickWindow *panelWindow = nullptr;
    Sidebar sidebar(kSidebarWidth, [&panelWindow](int margin) {
        if (panelWindow)
            LayerShellDock::setMargin(panelWindow, margin);
    });
    // pinned as the AI Native shell's third column the panel is exactly one third of the screen (the three columns are the same width, N-940)
    auto followScreen = [&sidebar](QScreen *screen) {
        if (!screen)
            return;
        sidebar.setPinnedWidth(screen->geometry().width() / 3);
        QObject::connect(screen, &QScreen::geometryChanged, &sidebar, [&sidebar, screen](const QRect &geometry) {
            if (screen == QGuiApplication::primaryScreen())
                sidebar.setPinnedWidth(geometry.width() / 3);
        });
    };
    followScreen(QGuiApplication::primaryScreen());
    QObject::connect(&app, &QGuiApplication::primaryScreenChanged, &sidebar, followScreen);
    PanelService service(&sidebar);

    DaemonClient client;
    // A desktop notice for a waiting approval is held back while the person is already looking at the panel: for the sidebar that is
    // open and focused (N-205, N-415a); for the normal window it is the active window.
    client.enableNotifications([&] {
        return docked ? sidebar.isViewing(panelWindow && panelWindow->isActive()) : QGuiApplication::applicationState() == Qt::ApplicationActive;
    });
    // The taskbar badge follows the number of approvals waiting. --demo-badge N shows N without a daemon, for the
    // screenshot in the live image (N-207). It sits on the pinned panel launcher, which stays in the taskbar as the opener.
    LauncherBadge badge;
    // N-702: a quiet job whose last run failed counts too, until it works again or the person stops it
    int failedJobs = 0;
    bool badgeForced = false;
    QObject::connect(&client, &DaemonClient::pendingCountChanged, &app, [&] {
        if (!badgeForced)
            badge.update(client.pendingCount() + failedJobs);
    });
    badge.update(client.pendingCount());
    for (int i = 1; i + 1 < argc; ++i) {
        if (QByteArray(argv[i]) == "--demo-badge") {
            badge.update(QByteArray(argv[i + 1]).toInt());
            badgeForced = true;
        }
    }
    // The tray item (N-415b): Plasma's system tray shows it and it follows the daemon's state; a click slides the sidebar. The tabs
    // keep two of its inputs (working and unread sessions) and hand them over through `trayCounts`. --demo-tray STATE[:N] forces a
    // state, for the screenshots and the live check.
    TrayCounts trayCounts;
    TrayItem tray;
    TrayState::Inputs forcedTray;
    bool trayForced = false;
    for (int i = 1; i + 1 < argc; ++i) {
        if (QByteArray(argv[i]) == "--demo-tray") {
            trayForced = TrayState::demoInputs(QString::fromLocal8Bit(argv[i + 1]), &forcedTray);
            if (!trayForced)
                qWarning("--demo-tray: expected idle, busy, needs-you[:N], unread, paused or offline");
        }
    }
    PrivateNetworkWatch privateNetwork;
    auto refreshTray = [&] {
        TrayState::Inputs in = trayForced ? forcedTray
                                          : TrayState::inputsFrom(client.connectionState(), client.pendingCount(), client.killSwitchJson(),
                                                                  trayCounts.working(), trayCounts.unread(), client.screenInUse(),
                                                                  failedJobs);
        if (!trayForced)
            in.privateNetworkDown = privateNetwork.down();
        tray.setInputs(in);
    };
    QObject::connect(&privateNetwork, &PrivateNetworkWatch::changed, &app, refreshTray);
    QTimer::singleShot(30 * 1000, &app, [&] { privateNetwork.start(); }); // not at the very start: the login is busy enough
    // The jobs' last results (N-702), read once a minute and whenever the daemon comes back; a job that worked says nothing.
    QTimer jobsTimer;
    auto readJobs = [&] {
        failedJobs = TrayState::failedJobs(client.jobList());
        if (!badgeForced)
            badge.update(client.pendingCount() + failedJobs);
        refreshTray();
    };
    QObject::connect(&jobsTimer, &QTimer::timeout, &app, readJobs);
    QObject::connect(&client, &DaemonClient::connectionChanged, &app, readJobs);
    jobsTimer.start(60 * 1000);
    QTimer::singleShot(0, &app, readJobs);

    // The quiet updater (N-704): the panel tells it when the person is away (KDE's idle detection is only seen inside the
    // session) and offers the updates that wait for the person, once a day at most.
    IdleReporter idle(IdleReporter::defaultPath());
    KIdleTime *idleTime = KIdleTime::instance();
    const int idleAfterMs = 60 * 1000;
    const int idleId = idleTime->addIdleTimeout(idleAfterMs);
    QObject::connect(idleTime, &KIdleTime::timeoutReached, &app, [&](int id, int) {
        if (id != idleId)
            return;
        idle.idleSince(QDateTime::currentSecsSinceEpoch() - idleAfterMs / 1000);
        idleTime->catchNextResumeEvent();
    });
    QObject::connect(idleTime, &KIdleTime::resumingFromIdle, &app, [&] { idle.active(); });
    UpdateOffer updateOffer;
    DesktopNotify updateNotice;
    QTimer offerTimer;
    auto maybeOffer = [&] {
        if (!updateOffer.due())
            return;
        updateOffer.offered();
        const int n = updateOffer.waiting();
        updateNotice.show(QStringLiteral("Updates Are Ready"),
                          n == 1 ? QStringLiteral("1 update is ready to install.") : QStringLiteral("%1 updates are ready to install.").arg(n),
                          {QStringLiteral("install"), QStringLiteral("Install"), QStringLiteral("later"), QStringLiteral("Later")}, false);
    };
    // a password box of the system's (a confirmed call, the chip unlock, the update install) must not be under the sidebar
    // (N-306h, N-812d): `restack` is set once the sidebar is docked
    bool updateInstalling = false;
    std::function<void()> restack = [] {};
    QObject::connect(&updateNotice, &DesktopNotify::actionChosen, &app, [&](int, const QString &action) {
        if (action != QLatin1String("install"))
            return; // Later: asked again the next day
        const QStringList command = UpdateOffer::installCommand();
        auto *install = new QProcess(&app);
        updateInstalling = true;
        restack();
        QObject::connect(install, &QProcess::finished, &app, [&, install](int code, QProcess::ExitStatus status) {
            install->deleteLater();
            updateInstalling = false;
            restack();
            if (status == QProcess::NormalExit && code == 0)
                updateNotice.show(QStringLiteral("Updates Installed"), QStringLiteral("Restart the computer to finish."), {}, false);
            else if (status != QProcess::NormalExit || (code != 126 && code != 127)) // 126, 127: the password box was closed
                updateNotice.show(QStringLiteral("Updates Not Installed"),
                                  QStringLiteral("The updates could not be installed, and nothing was changed."), {}, false);
        });
        install->start(command.first(), command.mid(1));
    });
    QObject::connect(&offerTimer, &QTimer::timeout, &app, maybeOffer);
    offerTimer.start(60 * 60 * 1000);
    QTimer::singleShot(5 * 60 * 1000, &app, maybeOffer);
    QObject::connect(&client, &DaemonClient::pendingCountChanged, &app, refreshTray);
    QObject::connect(&client, &DaemonClient::killSwitchChanged, &app, refreshTray);
    QObject::connect(&client, &DaemonClient::screenUseChanged, &app, refreshTray);
    QObject::connect(&client, &DaemonClient::connectionChanged, &app, refreshTray);
    QObject::connect(&trayCounts, &TrayCounts::changed, &app, refreshTray);
    QObject::connect(&tray, &TrayItem::activationTokenProvided, &service, &PanelService::SetActivationToken);
    QObject::connect(&client, &DaemonClient::activationTokenProvided, &service, &PanelService::SetActivationToken);
    QObject::connect(&tray, &TrayItem::activateRequested, &service, &PanelService::Toggle);
    QObject::connect(&tray, &TrayItem::approvalsRequested, &service, &PanelService::ShowApprovals);
    QObject::connect(&tray, &TrayItem::pauseRequested, &app, [&](bool) {
        // the kill switch (N-215): the click is recorded as the desktop device; the daemon's own change signal updates the icon.
        // A failure opens the sidebar, whose banner and status say where things stand.
        const QString error = client.engageKillSwitch(QStringLiteral("paused from the tray"));
        if (!error.isEmpty()) {
            qWarning("tray: %s", qPrintable(error));
            service.Show();
        }
    });
    // resuming asks for the person's password (N-812a): the banner's own button does it, never a call anyone can send the menu
    QObject::connect(&tray, &TrayItem::resumeRequested, &service, &PanelService::Show);
    // Started once this panel owns the bus name (a second launch that hands over and exits must not show a second icon).
    auto startTray = [&] {
        refreshTray();
        if (!tray.start())
            qWarning("tray: could not register the tray item on the session bus");
    };
    // --page N opens on that page (0 chat, 1 approvals, 2 audit log, 3 settings), for the screenshots in the live image (N-219).
    int startPage = 0;
    for (int i = 1; i + 1 < argc; ++i) {
        if (QByteArray(argv[i]) == "--page")
            startPage = qBound(0, QByteArray(argv[i + 1]).toInt(), 3);
    }
    // the tray item (N-415b) and a clicked notice ask for the approvals page through the same signal
    QObject::connect(&service, &PanelService::approvalsRequested, &client, &DaemonClient::showApprovalsRequested);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("daemon"), &client);
    SecretStore secretStore;
    engine.rootContext()->setContextProperty(QStringLiteral("secretStore"), &secretStore);
    // Export This Machine (N-517b): a USB stick suggested first, else Documents
    MachineExport machineExport;
    engine.rootContext()->setContextProperty(QStringLiteral("machineExport"), &machineExport);
    const QString exportFolder = MachineExport::suggestedFolder(
        QStringLiteral("/run/media/") + qEnvironmentVariable("USER"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    engine.rootContext()->setContextProperty(QStringLiteral("exportSuggested"),
                                             exportFolder + QStringLiteral("/") + QSysInfo::machineHostName() + QStringLiteral(".nisse"));
    // Unlock with This Computer's Chip (N-518d): the state needs no root; on and off go through pkexec
    TpmUnlock tpmUnlock;
    engine.rootContext()->setContextProperty(QStringLiteral("tpmUnlock"), &tpmUnlock);
    // Claude asks for a secret (N-706): the sidebar opens on the approvals page, where the password box is
    QObject::connect(&client, &DaemonClient::secretRequested, &service, &PanelService::ShowApprovals);
    ChoiceStore choiceStore;
    engine.rootContext()->setContextProperty(QStringLiteral("choices"), &choiceStore);
    // Windows-style paths in the AI's replies for the Windows-like Experience (N-925e): asked at start, whenever the panel comes out and when the person
    // changes their experience in Settings
    WindowsPaths windowsPaths;
    QObject::connect(&sidebar, &Sidebar::openChanged, &windowsPaths, [&] { if (sidebar.isOpen()) windowsPaths.refresh(); });
    QObject::connect(&choiceStore, &ChoiceStore::busyChanged, &windowsPaths, [&] { if (choiceStore.busy().isEmpty()) windowsPaths.refresh(); });
    QTimer::singleShot(0, &windowsPaths, &WindowsPaths::refresh);
    engine.rootContext()->setContextProperty(QStringLiteral("windowsPaths"), &windowsPaths);
    // the card in the empty Chat area while Claude Code is missing or signed out (N-515h): fed by the daemon's word about the install and by the
    // backend, and it looks again whenever the panel comes out, so it is current when the person sees it
    AiSetup aiSetup;
    aiSetup.setBackend(client.backendLabel());
    aiSetup.setInstallSentence(client.setupText());
    QObject::connect(&client, &DaemonClient::backendLabelChanged, &aiSetup, [&] { aiSetup.setBackend(client.backendLabel()); });
    QObject::connect(&client, &DaemonClient::setupChanged, &aiSetup, [&] { aiSetup.setInstallSentence(client.setupText()); });
    QObject::connect(&sidebar, &Sidebar::openChanged, &aiSetup, [&] { if (sidebar.isOpen()) aiSetup.refresh(); });
    QTimer::singleShot(0, &aiSetup, &AiSetup::refresh);
    engine.rootContext()->setContextProperty(QStringLiteral("aiSetup"), &aiSetup);
    engine.rootContext()->setContextProperty(QStringLiteral("sidebar"), &sidebar);
    engine.rootContext()->setContextProperty(QStringLiteral("trayCounts"), &trayCounts);
    engine.rootContext()->setContextProperty(QStringLiteral("sidebarDocked"), docked);
    engine.rootContext()->setContextProperty(QStringLiteral("startPage"), startPage);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    engine.loadFromModule("Nisse.Panel", "Main");
    panelWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));

    std::unique_ptr<EdgeStrip> strip;
    if (docked && panelWindow) {
        LayerShellDock::dockSidebar(panelWindow, kSidebarWidth); // before the first show: that is what makes it a layer surface
        // the password box of a choice change, a confirmed call, the chip unlock or the update install must not be under the
        // sidebar (N-306h, N-812d)
        restack = [&] {
            LayerShellDock::setBehind(panelWindow, choiceStore.asking() || client.confirming() || tpmUnlock.busy() || updateInstalling);
        };
        QObject::connect(&choiceStore, &ChoiceStore::askingChanged, panelWindow, [&] { restack(); });
        QObject::connect(&client, &DaemonClient::confirmingChanged, panelWindow, [&] { restack(); });
        QObject::connect(&tpmUnlock, &TpmUnlock::changed, panelWindow, [&] { restack(); });
        // Closed means UNMAPPED, and every open maps the surface fresh: KWin activates a layer surface when it is shown, but did not
        // honor a later activation request (live check 2026-11-19, Wayland trace: one keyboard enter at the first map, no key after).
        QObject::connect(&sidebar, &Sidebar::mapRequested, panelWindow, [&] { panelWindow->show(); });
        QObject::connect(&sidebar, &Sidebar::unmapRequested, panelWindow, [&] { panelWindow->hide(); });
        strip = std::make_unique<EdgeStrip>();
        strip->dock();
        QObject::connect(strip.get(), &EdgeStrip::entered, &sidebar, &Sidebar::edgeEntered);
        QObject::connect(strip.get(), &EdgeStrip::left, &sidebar, &Sidebar::edgeLeft);
        QObject::connect(panelWindow, &QQuickWindow::activeChanged, &app, [&] {
            if (panelWindow->isActive())
                sidebar.setFocused(true);
            else
                sidebar.focusLost();
        });
        // the pointer over the panel keeps a pointer-opened sidebar out; leaving it (and the edge) starts the half second before it slides away
        auto *pointerWatcher = new PointerWatcher(&sidebar);
        pointerWatcher->setParent(&app);
        panelWindow->installEventFilter(pointerWatcher);
        // Opened on purpose (tray, shortcut, notice, launch): ask the compositor to give the sidebar the keyboard. KWin gives an
        // on-demand layer surface the keyboard only on a click or an activation token (live check 2026-11-19: opened over D-Bus with
        // neither, the keys stayed with the window that had them), so the token of the launch that triggered this (Meta+N, a click on
        // the pinned icon) is forwarded by the second instance and used here.
        QObject::connect(&sidebar, &Sidebar::activateRequested, &app, [&] {
            const QString token = service.takeActivationToken();
            if (!token.isEmpty())
                qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
            panelWindow->requestActivate();
        });
        // N-940: pinned (the AI Native shell's third column) reserves its width and needs no edge strip
        QObject::connect(&sidebar, &Sidebar::widthChanged, panelWindow, [&] { LayerShellDock::resizeSidebar(panelWindow, sidebar.width()); });
        QObject::connect(&sidebar, &Sidebar::pinnedChanged, panelWindow, [&] {
            LayerShellDock::setExclusiveZone(panelWindow, sidebar.exclusiveZone());
            strip->setVisible(!sidebar.isPinned());
        });
        strip->show();
        if (!demoTray && !service.claim()) {
            // another panel took the name between the check and now: hand over to it and leave
            PanelService::callRunning(QStringLiteral("Toggle"));
            return 0;
        }
        startTray();
        if (action.startOpen)
            QTimer::singleShot(0, &sidebar, &Sidebar::show);
        if (action.startPinned)
            QTimer::singleShot(0, &sidebar, [&sidebar] { sidebar.setPinned(true); });
    } else if (panelWindow) {
        // a normal window (X11, tests, screenshots): the tray, the shortcut and a notice raise it, since there is no sidebar to slide
        // in (review N-812d: their clicks did nothing)
        QObject::connect(&sidebar, &Sidebar::activateRequested, &app, [&] {
            panelWindow->show();
            panelWindow->raise();
            panelWindow->requestActivate();
        });
        panelWindow->show();
        if (!windowed && !demoTray) {
            // where docking is not possible this is still the one panel: a second launch hands over to it (review N-812d)
            if (!service.claim()) {
                PanelService::callRunning(QStringLiteral("Show"));
                return 0;
            }
        }
        if (!windowed || trayForced)
            startTray(); // a normal window where docking is not possible (X11, tests) still gets the tray item
    }
    return app.exec();
}
