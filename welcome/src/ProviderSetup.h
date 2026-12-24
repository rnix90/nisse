// SPDX-License-Identifier: GPL-2.0-or-later
// The logic of the "Set Up Your AI" window for every provider but Claude (N-921g, docs/providers.md): which provider the person picked at setup, whether its program
// is installed, the install through nisse-fetch-provider, and the sign-in in a terminal window. It knows nothing of windows. Claude has its own class (ClaudeSetup).
#pragma once

#include <QObject>
#include <QProcess>
#include <QString>

class ProviderSetup : public QObject
{
    Q_OBJECT
    // the pick: claude, openai, google, xai, api or local
    Q_PROPERTY(QString provider READ provider NOTIFY providerChanged)
    Q_PROPERTY(QString title READ title NOTIFY providerChanged)
    // checking, missing, installing, no-network, no-room, failed, signed-out, signing-in, signed-in, manual (nisse cannot install it yet), elsewhere (nothing to do here),
    // needs-key and key-saved (Other API Key)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString stage READ stage NOTIFY stageChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(QString detail READ detail NOTIFY messageChanged)
    Q_PROPERTY(int step READ step NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)

public:
    explicit ProviderSetup(QObject *parent = nullptr);
    ~ProviderSetup() override;

    // The person's own pick (~/.config/nisse/provider, made by choose()), else what setup recorded for the whole system ($NISSE_PROVIDER_FILE for tests, else
    // /var/lib/nisse/provider). Anything that is not one of the six picks counts as claude.
    static QString chosen();

    QString provider() const { return m_provider; }
    QString title() const;
    QString state() const { return m_state; }
    QString stage() const { return m_stage; }
    QString message() const { return m_message; }
    QString detail() const { return m_detail; }
    int step() const;
    bool busy() const;

public Q_SLOTS:
    // The picker, for a session that had no setup page (the live one) or a person who changes their mind: writes the person's own pick and a backends file made
    // from the pick's template, and looks again. Returns an empty string, or one sentence saying why not. A backends file the person wrote themselves is never replaced.
    QString choose(const QString &pick);
    // Other API Key: the company's address, a model name and the key. The key goes to the wallet (nisse-secrets) and nowhere else; the backend is written into the
    // person's backends file. Returns an empty string, or one sentence saying why not; nothing is written when it refuses.
    QString saveKey(const QString &address, const QString &model, const QString &key, bool openAiStyle = false);
    void refresh();
    void install();
    void startSignIn();
    void cancelSignIn();

Q_SIGNALS:
    void providerChanged();
    void stateChanged();
    void stageChanged();
    void messageChanged();

private:
    QString program() const;     // the installed program, or empty
    QString cliName() const;     // codex, grok or agy: what the fetch is asked for and the sign-in is remembered by
    QString markerPath() const;
    QString keyMarkerPath() const;   // left when the key was saved, so a later window says so
    void setState(const QString &state, const QString &message = QString(), const QString &detail = QString());
    void setStage(const QString &stage);
    void killAndForget(QProcess *&p);

    QString m_provider;
    QString m_state;
    QString m_stage;
    QString m_message;
    QString m_detail;
    QString m_fetchLog;
    QProcess *m_fetch = nullptr;
    QProcess *m_terminal = nullptr;
    bool m_cancelled = false;
};
