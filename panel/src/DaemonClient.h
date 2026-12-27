// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusError>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QHash>
#include <QStringList>
#include <QTimer>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>

class ApprovalNotifier;
class DesktopNotify;

// Thin glue between QML and the org.nisse.Daemon1 D-Bus service. All logic lives in the daemon and in QML.
class DaemonClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString backendLabel READ backendLabel NOTIFY backendLabelChanged)
    Q_PROPERTY(QString authorityLabel READ authorityLabel NOTIFY authorityLabelChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY pendingCountChanged)
    // The usage status as the daemon's JSON (N-214); empty until it is known.
    Q_PROPERTY(QString usageJson READ usageJson NOTIFY usageChanged)
    // The kill switch as the daemon's JSON ({engaged, by, reason, since}) (N-215).
    Q_PROPERTY(QString killSwitchJson READ killSwitchJson NOTIFY killSwitchChanged)
    // A call waits for the person's password box (N-812d): the sidebar steps behind meanwhile.
    Q_PROPERTY(bool confirming READ confirming NOTIFY confirmingChanged)
    // Whether an AI used the screen in the last few seconds (N-621).
    Q_PROPERTY(bool screenInUse READ screenInUse NOTIFY screenUseChanged)
    // Whether the daemon is there (N-218): "connected", "waiting" (never seen since the panel started) or "restarting"
    // (it was there and went away), and the sentence for the person; empty when connected.
    Q_PROPERTY(QString connectionState READ connectionState NOTIFY connectionChanged)
    Q_PROPERTY(QString connectionText READ connectionText NOTIFY connectionChanged)
    // What the first-boot setup says is still missing (Claude Code not fetched yet); empty when nothing is.
    Q_PROPERTY(QString setupText READ setupText NOTIFY setupChanged)
    // whether that sentence is about Claude Code (its setup window can help) and not about a Windows program
    Q_PROPERTY(bool setupIsClaude READ setupIsClaude NOTIFY setupChanged)

public:
    explicit DaemonClient(QObject *parent = nullptr);
    ~DaemonClient() override;

    QString backendLabel() const { return m_backendLabel; }
    // "autonomous" or "supervised"; "daemon offline" when the daemon cannot be reached.
    QString authorityLabel() const { return m_authorityLabel; }

    // Empty string if the daemon cannot be reached.
    Q_INVOKABLE QString newSession();
    // Opens the Claude Code setup window (nisse-welcome --claude, N-515c).
    Q_INVOKABLE void openClaudeSetup();
    Q_INVOKABLE void send(const QString &session, const QString &text);
    // Stops the running turn of the session (the daemon answers with one done signal).
    Q_INVOKABLE void cancel(const QString &session);
    // The daemon's sessions (N-206), oldest first, one JSON object per string. Empty if it cannot be reached.
    Q_INVOKABLE QStringList sessions();
    // Each returns an error text, or an empty string when the daemon accepted it.
    Q_INVOKABLE QString renameSession(const QString &session, const QString &title);
    Q_INVOKABLE QString closeSession(const QString &session);
    // What the next daemon start does to a session: "always", "library" or "drop" (N-208).
    Q_INVOKABLE QString setKeepMode(const QString &session, const QString &mode);
    // Shows a library session as a tab again.
    Q_INVOKABLE QString openSession(const QString &session);
    // Remote access (N-209): the status as JSON ({enabled, running, restarts, error}), empty if the daemon is not reachable.
    Q_INVOKABLE QString remoteAccess();
    // Turns it on or off; returns an error text, or an empty string when the daemon accepted it.
    Q_INVOKABLE QString setRemoteAccess(bool on);
    // The configured backends (N-211), one JSON object per string: name, kind, target, model, base_url, default.
    Q_INVOKABLE QStringList backends();
    // Points a session at a backend by name (empty: the default). Returns an error text, or an empty string.
    Q_INVOKABLE QString setSessionBackend(const QString &session, const QString &backend);
    // The settings for the settings panel (N-216): the daemon's GetConfig JSON ({config, source, error, path}); empty if the
    // daemon is not reachable.
    Q_INVOKABLE QString config();
    // Saves edited settings (the `config` object as JSON) as the "desktop" device. Returns the daemon's refusal in words,
    // or an empty string when it saved them.
    Q_INVOKABLE QString saveConfig(const QString &configJson);
    // Searches the audit log (N-217): the query as JSON (session, tool, kind, source, since, until, text, limit, offset); the
    // daemon's answer as JSON ({records, total, scanned, offset, limit}), or an empty string if it could not be had.
    Q_INVOKABLE QString searchAudit(const QString &queryJson);
    // Exports every matching record as JSON lines to a file in the Documents folder. Returns the file's path, or "error: ..." in words.
    Q_INVOKABLE QString exportAudit(const QString &queryJson);
    // What happened in a session after event number `after` (the daemon's EventsSince, N-220), as the protocol's EventsPage
    // JSON; empty if it cannot be had.
    Q_INVOKABLE QString eventsSince(const QString &session, double after);
    // The newest event number this panel has seen for the session (0 if none).
    Q_INVOKABLE double lastSeq(const QString &session) const;
    // Says that events up to `seq` were taken from a page (a replay or a catch-up), so the same events arriving live are not
    // delivered a second time.
    Q_INVOKABLE void markSeen(const QString &session, double seq);
    // "Change This" for the desktop itself (N-940g): asks the AI for a change of the section `shell`, answers Keep?, goes one step back. Each returns an error text or an empty string.
    Q_INVOKABLE QString changeDesktop(const QString &request);
    Q_INVOKABLE QString keepChange(bool keep);
    Q_INVOKABLE QString undoDesktop();

    // Sync with paired devices (N-940d): {enabled, state, networks, error} as JSON, empty if the daemon is not reachable. `setSync` returns an error text or an empty string.
    Q_INVOKABLE QString sync();
    Q_INVOKABLE QString setSync(bool on);

    // Paired devices (N-221). `startPairing` returns the daemon's JSON ({code, expires_at, name, role}) or "error: ..." in
    // words; `devices` is one JSON object per string; `revokeDevice` returns an error text or an empty string.
    Q_INVOKABLE QString startPairing(const QString &name, bool approverOnly);
    Q_INVOKABLE void cancelPairing();
    Q_INVOKABLE QStringList devices();
    Q_INVOKABLE QString revokeDevice(const QString &id);
    // The last n audit records, one JSON object per string.
    Q_INVOKABLE QStringList auditTail(int n);
    // The changes nisse made that can be undone (N-311): the daemon's ListUndo as one JSON object {entries: [...], error: "..."}.
    // `error` is the daemon's or D-Bus's own words when the list could not be had (the daemon away, the tool failing), and the
    // entries are then empty.
    Q_INVOKABLE QString undoList();
    // Goes back to the state before the change `snapshot` (an entry's id) and restarts the computer, as the "desktop" device.
    // Returns the daemon's refusal in words, or an empty string when it accepted it.
    Q_INVOKABLE QString undo(qulonglong snapshot);
    // The AI's quiet jobs (N-701): the daemon's ListJobs as one JSON object {jobs: [...], error: "..."}, like undoList().
    Q_INVOKABLE QString jobList();
    // Stops a quiet job and deletes it (the person's Stop button). The daemon's refusal in words, or empty when it was done.
    Q_INVOKABLE QString removeJob(const QString &name);
    // The secrets ledger (N-706): the daemon's ListSecrets (every secret by area, no values), or {"error": "..."} in words.
    Q_INVOKABLE QString secretLedger();
    // The person's saved setup description (N-708), or empty.
    Q_INVOKABLE QString setupPrompt();
    // Runs the setup from `prompt` (RunSetup): the new session's id, or "error: " and the daemon's words.
    Q_INVOKABLE QString runSetup(const QString &prompt);
    // Removes nisse's own secret `name` (audited by the daemon). Its refusal in words, or empty when it was done.
    Q_INVOKABLE QString removeSecret(const QString &name);
    // Claude's asks for a secret still waiting, one JSON object per string (id, name, why, session, asked_at).
    Q_INVOKABLE QStringList pendingSecrets();
    // Answers an ask: "stored" (the panel put the value in the wallet itself) or "declined". Refusal in words, or empty.
    Q_INVOKABLE QString answerSecret(const QString &id, const QString &answer);
    // The password box alone (N-812d): before a secret goes in the wallet. Empty when the person confirmed.
    Q_INVOKABLE QString confirm();
    Q_INVOKABLE void refreshBackend();

    // The approvals queue (N-205). `state` is pending, approved, denied or expired; empty means all. One JSON object
    // per string, oldest first.
    Q_INVOKABLE QStringList approvals(const QString &state);
    // Decide as the "desktop" device. Each returns an error text, or an empty string when the daemon accepted it.
    Q_INVOKABLE QString approve(const QString &id);
    Q_INVOKABLE QString deny(const QString &id, const QString &reason);
    int pendingCount() const { return m_pendingCount; }
    QString usageJson() const { return m_usageJson; }
    QString killSwitchJson() const { return m_killSwitchJson; }
    bool screenInUse() const { return m_screenInUse; }
    QString connectionState() const;
    QString connectionText() const;
    QString setupText() const { return m_setupText; }
    bool setupIsClaude() const { return m_setupIsClaude; }
    // Stops all AI activity (N-215); the click is recorded as the "desktop" device. Returns an error text, or empty.
    Q_INVOKABLE QString engageKillSwitch(const QString &reason);
    Q_INVOKABLE QString releaseKillSwitch();
    // Asks the daemon to read the account's limits now (no model call); the answer arrives as usageJson.
    Q_INVOKABLE void refreshUsage();
    // Starts desktop notices for new approvals. `windowActive` says whether the panel window is in the foreground.
    void enableNotifications(std::function<bool()> windowActive);

    // "max", or "ollama @ host" for an Ollama backend.
    static QString labelFor(const QString &kind, const QString &baseUrl);

    bool confirming() const { return m_confirming > 0; }

signals:
    void confirmingChanged();
    void chunk(const QString &session, const QString &text);
    // What the AI is doing right now, in a plain phrase (N-901p).
    void activity(const QString &session, const QString &text);
    // A message another client sent into a session (the panel's own sends are not repeated here).
    void userMessage(const QString &session, const QString &text);
    void done(const QString &session);
    void failed(const QString &session, const QString &message);
    void backendLabelChanged();
    void authorityLabelChanged();
    void pendingCountChanged();
    // A session was made, renamed or closed, by this panel or by any other client (the daemon's SessionsChanged).
    void sessionsChanged();
    void usageChanged();
    void killSwitchChanged();
    void screenUseChanged();
    void connectionChanged();
    // The changed desktop is up and Keep? waits `seconds`, or a change was taken back and why (N-940g).
    void changeReady(const QString &section, uint seconds);
    void changeReverted(const QString &section, const QString &why);

    // Sync was turned on or off, or a private network came or went.
    void syncChanged();

    // A device was paired or revoked.
    void devicesChanged();
    // The daemon is back after being away: views read their data again.
    void reconnected();
    void setupChanged();
    // The remote access status changed (the same JSON as remoteAccess()).
    void remoteAccessChanged(const QString &json);
    // An approval was requested or decided (the daemon's ApprovalChanged signal).
    void approvalChanged(const QString &id, const QString &state);
    // A desktop notice was clicked: show the approvals.
    void showApprovalsRequested();
    // the activation token of a click on one of the panel's notices (review N-812d), for the sidebar to take the keyboard
    void activationTokenProvided(const QString &token);
    // Claude asks the person for a secret (N-706): the daemon's SecretRequested.
    void secretRequested(const QString &id, const QString &name, const QString &why, const QString &session);

private slots:
    void onChunk(const QString &session, const QString &text);
    void onActivity(const QString &session, const QString &text) { emit activity(session, text); }
    void onDone(const QString &session);
    void onFailed(const QString &session, const QString &message);
    void onApprovalChanged(const QString &id, const QString &state);
    void onSessionsChanged();
    void onSessionEvent(const QString &session, const QString &eventJson);
    void onUsageChanged(const QString &json);
    void onKillSwitchChanged(const QString &json);
    void onScreenUseChanged(bool inUse);
    void onDevicesChanged();
    void onServiceOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void tryConnect();
    void refreshSetup();
    void onRemoteAccessChanged(const QString &json);

private:
    // A call to the daemon; while it is away this answers at once with an error instead of waiting for D-Bus to give up.
    template<typename... Args>
    QDBusMessage invoke(const QString &method, Args &&...args)
    {
        if (!m_connected)
            return QDBusMessage::createError(QDBusError::ServiceUnknown, QStringLiteral("Waiting for the nisse daemon."));
        return m_iface.call(method, std::forward<Args>(args)...);
    }

    // A call the daemon confirms with the person's password first (N-812a): polkit's box is up meanwhile, so it waits longer
    // than the daemon gives the box (90 seconds), not the 5 seconds of an ordinary call. The panel keeps drawing while it waits
    // (BlockWithGui) and `confirming` is true, so the sidebar steps behind the box (N-812d).
    static constexpr int kConfirmWaitMs = 120000;
    // Undo also lists the snapshots and rolls back, the box's 90 seconds on top (N-812d).
    static constexpr int kUndoWaitMs = 600000;
    template<typename... Args>
    QDBusMessage confirmed(const QString &method, Args &&...args)
    {
        return confirmedFor(kConfirmWaitMs, method, std::forward<Args>(args)...);
    }
    template<typename... Args>
    QDBusMessage confirmedFor(int waitMs, const QString &method, Args &&...args)
    {
        if (!m_connected)
            return QDBusMessage::createError(QDBusError::ServiceUnknown, QStringLiteral("Waiting for the nisse daemon."));
        QDBusMessage call = QDBusMessage::createMethodCall(m_iface.service(), m_iface.path(), m_iface.interface(), method);
        call.setArguments({QVariant::fromValue(args)...});
        ++m_confirming;
        if (m_confirming == 1)
            emit confirmingChanged();
        const QDBusMessage reply = m_iface.connection().call(call, QDBus::BlockWithGui, waitMs);
        --m_confirming;
        if (m_confirming == 0)
            emit confirmingChanged();
        return reply;
    }

    QDBusInterface m_iface;
    int m_confirming = 0;
    QDBusServiceWatcher m_watcher;
    QTimer m_retry;
    QTimer m_setupTimer;
    int m_setupPollBase = 0;
    bool m_connected = false;
    bool m_everConnected = false;
    QString m_setupText;
    bool m_setupIsClaude = false;
    // The newest event number seen per session. A session in here is followed by its events; the older per-kind signals are
    // then repeats and are ignored.
    QHash<QString, qulonglong> m_lastSeq;
    // Texts this panel sent that their user_message events have not come back for yet.
    QHash<QString, QStringList> m_pendingLocal;

    void setConnected(bool connected);
    void reload();
    QString m_backendLabel = QStringLiteral("daemon offline");
    QString m_authorityLabel = QStringLiteral("daemon offline");
    int m_pendingCount = 0;
    QString m_usageJson;
    QString m_killSwitchJson;
    bool m_screenInUse = false;
    std::unique_ptr<ApprovalNotifier> m_notifier;
    std::unique_ptr<DesktopNotify> m_desktop;

    void updatePendingCount();
};
