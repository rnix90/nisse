// SPDX-License-Identifier: GPL-2.0-or-later
#include "DaemonClient.h"

#include <QProcess>

#include "ApprovalNotifier.h"
#include "DesktopNotify.h"
#include "MicWatcher.h"
#include "SetupText.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QJsonObject>
#include <QUrl>

namespace {
const QString kService = QStringLiteral("org.nisse.Daemon1");
const QString kPath = QStringLiteral("/org/nisse/Daemon1");
const QString kInterface = QStringLiteral("org.nisse.Daemon1");
}

DaemonClient::DaemonClient(QObject *parent)
    : QObject(parent)
    , m_iface(kService, kPath, kInterface, QDBusConnection::sessionBus())
    , m_watcher(kService, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForOwnerChange)
{
    m_iface.setTimeout(5000);
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kService, kPath, kInterface, QStringLiteral("MessageChunk"), this, SLOT(onChunk(QString, QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("Activity"), this, SLOT(onActivity(QString, QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("SessionDone"), this, SLOT(onDone(QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("SessionError"), this, SLOT(onFailed(QString, QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("SessionEvent"), this,
                SLOT(onSessionEvent(QString, QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("SessionsChanged"), this, SLOT(onSessionsChanged()));
    bus.connect(kService, kPath, kInterface, QStringLiteral("UsageChanged"), this, SLOT(onUsageChanged(QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("DevicesChanged"), this, SLOT(onDevicesChanged()));
    bus.connect(kService, kPath, kInterface, QStringLiteral("ChangeReady"), this, SIGNAL(changeReady(QString, uint)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("ChangeReverted"), this, SIGNAL(changeReverted(QString, QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("SyncChanged"), this, SIGNAL(syncChanged()));
    bus.connect(kService, kPath, kInterface, QStringLiteral("SecretRequested"), this,
                SIGNAL(secretRequested(QString, QString, QString, QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("KillSwitchChanged"), this,
                SLOT(onKillSwitchChanged(QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("ScreenUseChanged"), this, SLOT(onScreenUseChanged(bool)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("RemoteAccessChanged"), this,
                SLOT(onRemoteAccessChanged(QString)));
    bus.connect(kService, kPath, kInterface, QStringLiteral("ApprovalChanged"), this,
                SLOT(onApprovalChanged(QString, QString)));
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &DaemonClient::onServiceOwnerChanged);
    m_retry.setInterval(2000);
    connect(&m_retry, &QTimer::timeout, this, &DaemonClient::tryConnect);
    // How often the setup status is looked at (tests shorten it)
    m_setupPollBase = qEnvironmentVariableIntValue("NISSE_PANEL_SETUP_POLL_MS") > 0
                                 ? qEnvironmentVariableIntValue("NISSE_PANEL_SETUP_POLL_MS")
                                 : 30000;
    m_setupTimer.setInterval(m_setupPollBase);
    connect(&m_setupTimer, &QTimer::timeout, this, &DaemonClient::refreshSetup);
    const bool up = bus.interface() && bus.interface()->isServiceRegistered(kService);
    if (up) {
        m_connected = true;
        m_everConnected = true;
        reload();
        refreshSetup();
    } else {
        // Not there yet (the panel started first, or the daemon is starting): say so, and keep asking, which also lets D-Bus
        // start it. Nothing here waits for it.
        m_retry.start();
        QTimer::singleShot(0, this, &DaemonClient::tryConnect);
    }
}

DaemonClient::~DaemonClient() = default;

QString DaemonClient::connectionState() const
{
    if (m_connected)
        return QStringLiteral("connected");
    return m_everConnected ? QStringLiteral("restarting") : QStringLiteral("waiting");
}

QString DaemonClient::connectionText() const
{
    if (m_connected)
        return QString();
    return m_everConnected ? tr("The nisse daemon is restarting. This usually takes a few seconds.")
                           : tr("Waiting for connection to the nisse daemon.");
}

void DaemonClient::setConnected(bool connected)
{
    if (m_connected == connected)
        return;
    m_connected = connected;
    if (connected) {
        const bool wasAway = m_everConnected;
        m_everConnected = true;
        m_retry.stop();
        reload();
        refreshSetup();
        emit connectionChanged();
        if (wasAway)
            emit reconnected();
    } else {
        m_setupTimer.stop();
        m_retry.start();
        // Without the daemon nothing says when the AI stops, so the mark must not stay up.
        onScreenUseChanged(false);
        emit connectionChanged();
    }
}

void DaemonClient::reload()
{
    refreshBackend();
    updatePendingCount();
    const QDBusReply<QString> usage = invoke(QStringLiteral("GetUsage"));
    if (usage.isValid())
        onUsageChanged(usage.value());
    const QDBusReply<QString> kill = invoke(QStringLiteral("GetKillSwitch"));
    if (kill.isValid())
        onKillSwitchChanged(kill.value());
    const QDBusReply<bool> screen = invoke(QStringLiteral("GetScreenUse"));
    if (screen.isValid())
        onScreenUseChanged(screen.value());
}

void DaemonClient::onServiceOwnerChanged(const QString &, const QString &, const QString &newOwner)
{
    setConnected(!newOwner.isEmpty());
}

void DaemonClient::tryConnect()
{
    if (m_connected)
        return;
    // Any call will do; it also asks D-Bus to start the daemon if it is installed but not running.
    auto *watcher = new QDBusPendingCallWatcher(m_iface.asyncCall(QStringLiteral("GetAuthority")), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        if (!w->isError())
            setConnected(true);
        w->deleteLater();
    });
}

void DaemonClient::refreshSetup()
{
    if (!m_connected)
        return;
    auto *watcher = new QDBusPendingCallWatcher(m_iface.asyncCall(QStringLiteral("GetSetupStatus")), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        const QDBusPendingReply<QString> reply = *w;
        QString text;
        bool windowsBusy = false;
        bool aboutClaude = false;
        if (reply.isValid()) {
            const QJsonObject status = QJsonDocument::fromJson(reply.value().toUtf8()).object();
            const QString claude = status.value(QStringLiteral("claude")).toString();
            const QString windows = status.value(QStringLiteral("windows")).toString();
            text = setupLine(claude, windows);
            aboutClaude = !setupSentence(claude).isEmpty();
            windowsBusy = !windowsSentence(windows).isEmpty();
        }
        if (text != m_setupText || aboutClaude != m_setupIsClaude) {
            m_setupText = text;
            m_setupIsClaude = aboutClaude;
            emit setupChanged();
        }
        // keep looking, so that a sentence comes when a Windows program is started and goes away by itself
        if (m_connected)
            m_setupTimer.start(setupPollMs(m_setupPollBase, windowsBusy));
        w->deleteLater();
    });
}

void DaemonClient::openClaudeSetup()
{
    QProcess::startDetached(QStringLiteral("nisse-welcome"), {QStringLiteral("--claude")});
}

QString DaemonClient::newSession()
{
    QDBusReply<QString> reply = invoke(QStringLiteral("NewSession"));
    return reply.isValid() ? reply.value() : QString();
}

void DaemonClient::send(const QString &session, const QString &text)
{
    m_pendingLocal[session].append(text);
    auto *watcher = new QDBusPendingCallWatcher(m_iface.asyncCall(QStringLiteral("SendMessage"), session, text), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, session, text](QDBusPendingCallWatcher *w) {
        if (w->isError()) {
            // the daemon never got it, so no event will come back for it: without this every later message would show twice
            // (review N-812d)
            QStringList &pending = m_pendingLocal[session];
            const qsizetype at = pending.lastIndexOf(text);
            if (at >= 0)
                pending.removeAt(at);
            emit failed(session, tr("Could not reach the nisse daemon: %1.").arg(w->error().message()));
            emit done(session);
        }
        w->deleteLater();
    });
}

void DaemonClient::cancel(const QString &session)
{
    auto *watcher = new QDBusPendingCallWatcher(m_iface.asyncCall(QStringLiteral("Cancel"), session), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, session](QDBusPendingCallWatcher *w) {
        if (w->isError()) {
            // No done signal will come for a call that never arrived: unlock the chat ourselves.
            emit failed(session, tr("Could not stop: %1.").arg(w->error().message()));
            emit done(session);
        }
        w->deleteLater();
    });
}

QStringList DaemonClient::sessions()
{
    QDBusReply<QStringList> reply = invoke(QStringLiteral("ListSessions"));
    return reply.isValid() ? reply.value() : QStringList();
}

QString DaemonClient::renameSession(const QString &session, const QString &title)
{
    const QDBusMessage reply = invoke(QStringLiteral("RenameSession"), session, title);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::closeSession(const QString &session)
{
    const QDBusMessage reply = invoke(QStringLiteral("CloseSession"), session);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::setKeepMode(const QString &session, const QString &mode)
{
    const QDBusMessage reply = invoke(QStringLiteral("SetKeepMode"), session, mode);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::openSession(const QString &session)
{
    const QDBusMessage reply = invoke(QStringLiteral("OpenSession"), session);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::remoteAccess()
{
    QDBusReply<QString> reply = invoke(QStringLiteral("GetRemoteAccess"));
    return reply.isValid() ? reply.value() : QString();
}

QString DaemonClient::setRemoteAccess(bool on)
{
    const QDBusMessage reply = confirmed(QStringLiteral("SetRemoteAccess"), on);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QStringList DaemonClient::backends()
{
    QDBusReply<QStringList> reply = invoke(QStringLiteral("ListBackends"));
    return reply.isValid() ? reply.value() : QStringList();
}

QString DaemonClient::setSessionBackend(const QString &session, const QString &backend)
{
    const QDBusMessage reply = invoke(QStringLiteral("SetSessionBackend"), session, backend);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::config()
{
    QDBusReply<QString> reply = invoke(QStringLiteral("GetConfig"));
    return reply.isValid() ? reply.value() : QString();
}

QString DaemonClient::saveConfig(const QString &configJson)
{
    const QDBusMessage reply = confirmed(QStringLiteral("SetConfig"), configJson, QStringLiteral("desktop"));
    if (reply.type() == QDBusMessage::ReplyMessage) {
        refreshBackend();
        return QString();
    }
    return reply.errorMessage();
}

QString DaemonClient::undoList()
{
    QJsonObject out;
    QJsonArray entries;
    const QDBusMessage reply = invoke(QStringLiteral("ListUndo"));
    if (reply.type() != QDBusMessage::ReplyMessage) {
        out.insert(QStringLiteral("entries"), entries);
        out.insert(QStringLiteral("error"), reply.errorMessage());
    } else {
        const QStringList lines = reply.arguments().value(0).toStringList();
        for (const QString &line : lines) {
            const QJsonDocument doc = QJsonDocument::fromJson(line.toUtf8());
            if (doc.isObject())
                entries.append(doc.object()); // a damaged entry is skipped
        }
        out.insert(QStringLiteral("entries"), entries);
        out.insert(QStringLiteral("error"), QString());
    }
    return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

QString DaemonClient::undo(qulonglong snapshot)
{
    const QDBusMessage reply = confirmedFor(kUndoWaitMs, QStringLiteral("Undo"), snapshot, QStringLiteral("desktop"));
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::jobList()
{
    QJsonObject out;
    QJsonArray jobs;
    const QDBusMessage reply = invoke(QStringLiteral("ListJobs"));
    if (reply.type() != QDBusMessage::ReplyMessage) {
        out.insert(QStringLiteral("error"), reply.errorMessage());
    } else {
        const QStringList lines = reply.arguments().value(0).toStringList();
        for (const QString &line : lines) {
            const QJsonDocument doc = QJsonDocument::fromJson(line.toUtf8());
            if (doc.isObject())
                jobs.append(doc.object()); // a damaged entry is skipped
        }
        out.insert(QStringLiteral("error"), QString());
    }
    out.insert(QStringLiteral("jobs"), jobs);
    return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

QString DaemonClient::setupPrompt()
{
    QDBusReply<QString> reply = invoke(QStringLiteral("GetSetupPrompt"));
    return reply.isValid() ? reply.value() : QString();
}

QString DaemonClient::runSetup(const QString &prompt)
{
    const QDBusMessage reply = confirmed(QStringLiteral("RunSetup"), prompt);
    if (reply.type() != QDBusMessage::ReplyMessage)
        return QStringLiteral("error: ") + reply.errorMessage();
    return reply.arguments().value(0).toString();
}

QString DaemonClient::secretLedger()
{
    const QDBusMessage reply = invoke(QStringLiteral("ListSecrets"));
    if (reply.type() != QDBusMessage::ReplyMessage) {
        QJsonObject out;
        out.insert(QStringLiteral("error"), reply.errorMessage());
        return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
    }
    return reply.arguments().value(0).toString();
}

QString DaemonClient::removeSecret(const QString &name)
{
    const QDBusMessage reply = confirmed(QStringLiteral("RemoveSecret"), name);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QStringList DaemonClient::pendingSecrets()
{
    QDBusReply<QStringList> reply = invoke(QStringLiteral("PendingSecrets"));
    return reply.isValid() ? reply.value() : QStringList();
}

QString DaemonClient::confirm()
{
    const QDBusMessage reply = confirmed(QStringLiteral("Confirm"));
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::answerSecret(const QString &id, const QString &answer)
{
    const QDBusMessage reply = confirmed(QStringLiteral("AnswerSecret"), id, answer);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::removeJob(const QString &name)
{
    const QDBusMessage reply = invoke(QStringLiteral("RemoveJob"), name);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::searchAudit(const QString &queryJson)
{
    QDBusReply<QString> reply = invoke(QStringLiteral("SearchAudit"), queryJson);
    return reply.isValid() ? reply.value() : QString();
}

QString DaemonClient::exportAudit(const QString &queryJson)
{
    const QDBusMessage reply = invoke(QStringLiteral("ExportAudit"), queryJson);
    if (reply.type() != QDBusMessage::ReplyMessage)
        return QStringLiteral("error: ") + reply.errorMessage();
    QString folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (folder.isEmpty())
        folder = QDir::homePath();
    QDir().mkpath(folder);
    const QString path = QDir(folder).filePath(QStringLiteral("nisse-audit-%1.jsonl")
                                                   .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmmss"))));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return QStringLiteral("error: cannot write ") + path + QStringLiteral(": ") + file.errorString();
    // a full disk must not be reported as a finished export (review N-812d)
    const QByteArray text = reply.arguments().value(0).toString().toUtf8();
    if (file.write(text) != text.size() || !file.flush()) {
        const QString why = file.errorString();
        file.close();
        QFile::remove(path);
        return QStringLiteral("error: cannot write ") + path + QStringLiteral(": ") + why;
    }
    return path;
}

QStringList DaemonClient::auditTail(int n)
{
    QDBusReply<QStringList> reply = invoke(QStringLiteral("AuditTail"), static_cast<uint>(qMax(0, n)));
    return reply.isValid() ? reply.value() : QStringList();
}

void DaemonClient::refreshBackend()
{
    const QDBusMessage reply = invoke(QStringLiteral("GetBackend"));
    QString label = QStringLiteral("daemon offline");
    if (reply.type() == QDBusMessage::ReplyMessage && reply.arguments().size() == 4)
        label = labelFor(reply.arguments().at(1).toString(), reply.arguments().at(2).toString());
    if (label != m_backendLabel) {
        m_backendLabel = label;
        emit backendLabelChanged();
    }

    const QDBusMessage authority = invoke(QStringLiteral("GetAuthority"));
    QString authorityText = QStringLiteral("daemon offline");
    if (authority.type() == QDBusMessage::ReplyMessage && authority.arguments().size() == 1)
        authorityText = authority.arguments().at(0).toString();
    if (authorityText != m_authorityLabel) {
        m_authorityLabel = authorityText;
        emit authorityLabelChanged();
    }
}

QString DaemonClient::labelFor(const QString &kind, const QString &baseUrl)
{
    if (kind != QStringLiteral("ollama"))
        return kind;
    const QString host = QUrl(baseUrl).host();
    return QStringLiteral("ollama @ ") + (host.isEmpty() ? baseUrl : host);
}

// The older per-kind signals are only used for a session the panel is not following through its events (for example a
// send to a session the daemon does not know, which has no events).
void DaemonClient::onChunk(const QString &session, const QString &text)
{
    if (m_lastSeq.contains(session))
        return;
    emit chunk(session, text);
}

void DaemonClient::onDone(const QString &session)
{
    if (m_lastSeq.contains(session))
        return;
    refreshBackend();
    emit done(session);
}

void DaemonClient::onFailed(const QString &session, const QString &message)
{
    if (m_lastSeq.contains(session))
        return;
    emit failed(session, message);
}

QString DaemonClient::eventsSince(const QString &session, double after)
{
    QDBusReply<QString> reply = invoke(QStringLiteral("EventsSince"), session, static_cast<qulonglong>(qMax(0.0, after)), 0u);
    return reply.isValid() ? reply.value() : QString();
}

double DaemonClient::lastSeq(const QString &session) const
{
    return static_cast<double>(m_lastSeq.value(session, 0));
}

void DaemonClient::markSeen(const QString &session, double seq)
{
    const qulonglong value = static_cast<qulonglong>(qMax(0.0, seq));
    if (!m_lastSeq.contains(session) || m_lastSeq.value(session) < value)
        m_lastSeq[session] = value;
}

// One event of a session, in order. An event at or below the newest number seen is a repeat (it was already delivered, or
// came in a page that was just read) and is dropped, so every event reaches the panel exactly once.
void DaemonClient::onSessionEvent(const QString &session, const QString &eventJson)
{
    const QJsonObject event = QJsonDocument::fromJson(eventJson.toUtf8()).object();
    const qulonglong seq = static_cast<qulonglong>(event.value(QStringLiteral("seq")).toDouble());
    if (seq == 0)
        return;
    if (m_lastSeq.contains(session) && seq <= m_lastSeq.value(session))
        return;
    m_lastSeq[session] = seq;
    const QString type = event.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("chunk")) {
        emit chunk(session, event.value(QStringLiteral("text")).toString());
    } else if (type == QLatin1String("error")) {
        emit failed(session, event.value(QStringLiteral("message")).toString());
    } else if (type == QLatin1String("done")) {
        refreshBackend();
        emit done(session);
    } else if (type == QLatin1String("user_message")) {
        const QString text = event.value(QStringLiteral("text")).toString();
        QStringList &pending = m_pendingLocal[session];
        if (!pending.isEmpty() && pending.first() == text)
            pending.removeFirst(); // this panel's own message: its bubble is already there
        else
            emit userMessage(session, text);
    }
}

QStringList DaemonClient::approvals(const QString &state)
{
    QDBusReply<QStringList> reply = invoke(QStringLiteral("ListApprovals"), state);
    return reply.isValid() ? reply.value() : QStringList();
}

QString DaemonClient::approve(const QString &id)
{
    const QDBusMessage reply = confirmed(QStringLiteral("Approve"), id, QStringLiteral("desktop"));
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::deny(const QString &id, const QString &reason)
{
    const QDBusMessage reply = invoke(QStringLiteral("Deny"), id, QStringLiteral("desktop"), reason);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

void DaemonClient::updatePendingCount()
{
    const int count = approvals(QStringLiteral("pending")).size();
    if (count != m_pendingCount) {
        m_pendingCount = count;
        emit pendingCountChanged();
    }
}

void DaemonClient::enableNotifications(std::function<bool()> windowActive)
{
    m_desktop = std::make_unique<DesktopNotify>();
    connect(m_desktop.get(), &DesktopNotify::activated, this, &DaemonClient::showApprovalsRequested);
    connect(m_desktop.get(), &DesktopNotify::activationTokenProvided, this, &DaemonClient::activationTokenProvided);
    DesktopNotify *desktop = m_desktop.get();
    m_notifier = std::make_unique<ApprovalNotifier>(ApprovalNotifier::Hooks{
        std::move(windowActive), [this](std::function<void(bool)> done) { Mic::check(this, std::move(done)); },
        [desktop](const QString &title, const QString &body) { return desktop->show(title, body); },
        [desktop](int key) { desktop->close(key); }});
}

void DaemonClient::onRemoteAccessChanged(const QString &json)
{
    emit remoteAccessChanged(json);
}

QString DaemonClient::changeDesktop(const QString &request)
{
    QDBusReply<QString> reply = invoke(QStringLiteral("ChangeSection"), QStringLiteral("shell"), request);
    if (!reply.isValid())
        return tr("The nisse daemon did not answer.");
    const QJsonObject o = QJsonDocument::fromJson(reply.value().toUtf8()).object();
    return o.value(QStringLiteral("ok")).toBool() ? QString() : o.value(QStringLiteral("error")).toString(tr("The change could not be started."));
}

QString DaemonClient::keepChange(bool keep)
{
    QDBusReply<bool> reply = invoke(QStringLiteral("KeepChange"), keep);
    return reply.isValid() && reply.value() ? QString() : tr("There was nothing to answer any more.");
}

QString DaemonClient::undoDesktop()
{
    QDBusReply<bool> reply = invoke(QStringLiteral("UndoChange"), QStringLiteral("shell"));
    return reply.isValid() && reply.value() ? QString() : tr("There is no earlier desktop to go back to.");
}

QString DaemonClient::sync()
{
    QDBusReply<QString> reply = invoke(QStringLiteral("GetSync"));
    return reply.isValid() ? reply.value() : QString();
}

QString DaemonClient::setSync(bool on)
{
    const QDBusMessage reply = confirmed(QStringLiteral("SetSync"), on);
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

QString DaemonClient::startPairing(const QString &name, bool approverOnly)
{
    const QDBusMessage reply = confirmed(QStringLiteral("StartPairing"), name,
                                      approverOnly ? QStringLiteral("approver") : QStringLiteral("full"));
    if (reply.type() != QDBusMessage::ReplyMessage)
        return QStringLiteral("error: ") + reply.errorMessage();
    return reply.arguments().value(0).toString();
}

void DaemonClient::cancelPairing()
{
    invoke(QStringLiteral("CancelPairing"));
}

QStringList DaemonClient::devices()
{
    QDBusReply<QStringList> reply = invoke(QStringLiteral("ListDevices"));
    return reply.isValid() ? reply.value() : QStringList();
}

QString DaemonClient::revokeDevice(const QString &id)
{
    const QDBusMessage reply = confirmed(QStringLiteral("RevokeDevice"), id, QStringLiteral("desktop"));
    return reply.type() == QDBusMessage::ReplyMessage ? QString() : reply.errorMessage();
}

void DaemonClient::onDevicesChanged()
{
    emit devicesChanged();
}

QString DaemonClient::engageKillSwitch(const QString &reason)
{
    const QDBusMessage reply = invoke(QStringLiteral("EngageKillSwitch"), QStringLiteral("desktop"), reason);
    if (reply.type() != QDBusMessage::ReplyMessage)
        return reply.errorMessage();
    onKillSwitchChanged(reply.arguments().value(0).toString());
    return QString();
}

QString DaemonClient::releaseKillSwitch()
{
    const QDBusMessage reply = confirmed(QStringLiteral("ReleaseKillSwitch"), QStringLiteral("desktop"));
    if (reply.type() != QDBusMessage::ReplyMessage)
        return reply.errorMessage();
    onKillSwitchChanged(reply.arguments().value(0).toString());
    return QString();
}

void DaemonClient::onKillSwitchChanged(const QString &json)
{
    if (json == m_killSwitchJson)
        return;
    m_killSwitchJson = json;
    emit killSwitchChanged();
}

void DaemonClient::onScreenUseChanged(bool inUse)
{
    if (inUse == m_screenInUse)
        return;
    m_screenInUse = inUse;
    emit screenUseChanged();
}

void DaemonClient::refreshUsage()
{
    auto *watcher = new QDBusPendingCallWatcher(m_iface.asyncCall(QStringLiteral("RefreshUsage")), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        const QDBusPendingReply<QString> reply = *w;
        if (reply.isValid())
            onUsageChanged(reply.value());
        w->deleteLater();
    });
}

void DaemonClient::onUsageChanged(const QString &json)
{
    if (json == m_usageJson)
        return;
    m_usageJson = json;
    emit usageChanged();
}

void DaemonClient::onSessionsChanged()
{
    emit sessionsChanged();
}

void DaemonClient::onApprovalChanged(const QString &id, const QString &state)
{
    updatePendingCount();
    if (m_notifier) {
        if (state == QLatin1String("pending")) {
            for (const QString &line : approvals(QStringLiteral("pending"))) {
                const QJsonObject a = QJsonDocument::fromJson(line.toUtf8()).object();
                if (a.value(QStringLiteral("id")).toString() == id) {
                    m_notifier->pending(id, a.value(QStringLiteral("summary")).toString());
                    break;
                }
            }
        } else {
            m_notifier->resolved(id);
        }
    }
    emit approvalChanged(id, state);
}
