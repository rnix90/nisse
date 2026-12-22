// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

// The card in the empty Chat area while the AI is not set up (N-515h, Bert 2026-12-21): one big button that opens the setup window, shown while
// Claude Code is missing, or signed out when the main backend is the Claude account. It reads the same facts as the banner (the daemon's word about the
// first-boot fetch) plus what `claude auth status --json` says, runs as the person, and opens the same window (`nisse-welcome --claude`).
//
// Written so that another provider (N-920, N-921) is another entry of `Provider`: its name, how to find it, how to ask whether it is signed in, the
// window that sets it up and the words. Only Claude Code has an entry today; nothing is guessed about the others.
class AiSetup : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(bool cardVisible READ cardVisible NOTIFY changed)
    Q_PROPERTY(QString headline READ headline NOTIFY changed)
    Q_PROPERTY(QString sentence READ sentence NOTIFY changed)
    Q_PROPERTY(QString button READ button NOTIFY changed)
public:
    explicit AiSetup(QObject *parent = nullptr);

    // checking (first look not done), missing (not installed), signed-out, ready (installed and signed in, or nothing to nag about)
    QString state() const { return m_state; }
    bool cardVisible() const;
    QString headline() const;
    QString sentence() const;
    QString button() const;

    void setRecheckMs(int ms) { m_recheckMs = ms; }

public slots:
    void setBackend(const QString &label);            // the panel's backend label: "max" is the Claude account
    void setInstallSentence(const QString &sentence); // what the daemon says about the first-boot fetch ("" when nothing)
    void refresh();                                   // look again: is it installed, is it signed in
    void open();                                      // the setup window; the card looks again when it is closed

signals:
    void changed();

private:
    void setState(const QString &state);
    void applyAuth(const QByteArray &output);
    void watchOpener();

    QString m_state = QStringLiteral("checking");
    QString m_backend;
    QString m_installSentence;
    int m_recheckMs = 30000;
    QProcess *m_status = nullptr;
    QTimer m_recheck;
    QTimer m_openerWatch;
    qint64 m_openerPid = 0;
};
