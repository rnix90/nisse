// SPDX-License-Identifier: GPL-2.0-or-later
// The logic of the Claude Code setup window (N-515c, docs/claude-code-setup.md): is Claude Code installed, is it signed in, and the three
// jobs that change that (install, sign in, sign out). It runs nisse-fetch-claude and claude as child programs and knows nothing of windows.
#pragma once

#include <QObject>
#include <QProcess>
#include <QString>

class QTimer;

class ClaudeSetup : public QObject
{
    Q_OBJECT
    // checking, missing, no-network, no-room, installing, failed, signed-out, signing-in, wrong-code, signed-in
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    // while installing: checking, downloading or finishing (the installer prints stage lines and no numbers, so there is no percentage)
    Q_PROPERTY(QString stage READ stage NOTIFY stageChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(QString detail READ detail NOTIFY messageChanged)
    Q_PROPERTY(QString signInUrl READ signInUrl NOTIFY signInUrlChanged)
    Q_PROPERTY(QString account READ account NOTIFY accountChanged)
    Q_PROPERTY(int step READ step NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)

public:
    explicit ClaudeSetup(QObject *parent = nullptr);
    ~ClaudeSetup() override;

    QString state() const { return m_state; }
    QString stage() const { return m_stage; }
    QString message() const { return m_message; }
    QString detail() const { return m_detail; }
    QString signInUrl() const { return m_url; }
    QString account() const { return m_account; }
    int step() const;
    bool busy() const;

    // Where claude would be: $NISSE_CLAUDE (tests), then ~/.local/bin/claude, then the PATH. Empty when it is not installed.
    static QString findClaude();
    static QString fetchProgram();

public Q_SLOTS:
    void refresh();
    void install();
    void startSignIn();
    void submitCode(const QString &code);
    void cancelSignIn();
    void signOut();

Q_SIGNALS:
    void stateChanged();
    void stageChanged();
    void messageChanged();
    void signInUrlChanged();
    void accountChanged();

private:
    void setState(const QString &state, const QString &message = QString(), const QString &detail = QString());
    void setStage(const QString &stage);
    void setAccount(const QString &account);
    void readInstallerOutput();
    void readLoginOutput();
    void killAndForget(QProcess *&p);

    QString m_state;
    QString m_stage;
    QString m_message;
    QString m_detail;
    QString m_url;
    QString m_account;
    QProcess *m_status = nullptr;
    QProcess *m_fetch = nullptr;
    QProcess *m_login = nullptr;
    QProcess *m_logout = nullptr;
    QString m_fetchLog;
    QString m_loginLog;
    int m_invalidSeen = 0;
    bool m_cancelled = false;
};
