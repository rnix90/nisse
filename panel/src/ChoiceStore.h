// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <functional>

// The install choices as Settings reads and changes them (N-306h). Listing is done as the person. A change goes through
// pkexec, which asks for an administrator's password in the system's own box and runs `nisse-choices change` and nothing
// else. Removing the kept local model is the one other thing it asks root for. One change at a time.
class ChoiceStore : public QObject
{
    Q_OBJECT
    // The output of `nisse-choices list --json` and of `nisse-extras list`, as they came; empty when there is none.
    Q_PROPERTY(QString choices READ choices NOTIFY changed)
    Q_PROPERTY(QString extras READ extras NOTIFY changed)
    // A listing program is there and did not give a usable list.
    // The person's own experience (windows-like or unix-like), as the experience program says; empty until it has answered (N-929).
    Q_PROPERTY(QString ownExperience READ ownExperience NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
    // The downloaded local model is on this computer, whether or not it is the eye.
    Q_PROPERTY(bool eyeKept READ eyeKept NOTIFY changed)
    // The id being changed; empty when nothing is.
    Q_PROPERTY(QString busy READ busy NOTIFY busyChanged)
    // True from asking for a change until the engine says it has begun: the password box may be up.
    Q_PROPERTY(bool asking READ asking NOTIFY askingChanged)
    Q_PROPERTY(QString errorId READ errorId NOTIFY errorChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit ChoiceStore(const QString &choices = QStringLiteral("/usr/bin/nisse-choices"),
                         const QString &extras = QStringLiteral("/usr/bin/nisse-extras"),
                         const QString &elevate = QStringLiteral("/usr/bin/pkexec"),
                         const QString &eye = QStringLiteral("/usr/libexec/nisse/nisse-eye-setup"),
                         const QString &experience = QStringLiteral("/usr/bin/nisse-experience"), QObject *parent = nullptr);
    ~ChoiceStore() override;

    QString choices() const { return m_choices; }
    QString extras() const { return m_extras; }
    bool failed() const { return m_choicesFailed || m_extrasFailed; }
    bool eyeKept() const { return m_eyeKept; }
    QString busy() const { return m_busy; }
    bool asking() const { return m_asking; }
    QString errorId() const { return m_errorId; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void change(const QString &id, const QString &value);
    Q_INVOKABLE void removeEye();
    // Opens the Map Network Drive window (N-929): where Settings maps a drive in the Unix-like experience.
    Q_INVOKABLE void openNetworkDrives();
    void setDriveOpener(const QString &program, const QStringList &arguments);
    QString ownExperience() const { return m_ownExperience; }
    // The window that follows a changed AI (nisse-welcome --claude by default; it follows the pick). Tests give a stand-in.
    void setAiOpener(const QString &program, const QStringList &arguments);
    // The window that follows a picked private network: the terminal that signs in (nisse-private-network-window by default).
    void setNetworkOpener(const QString &program, const QStringList &arguments);

signals:
    void changed();
    void busyChanged();
    void askingChanged();
    // The list of options has just been read (or failed).
    void extrasListed();
    void errorChanged();

private:
    // Runs a listing; `done` gets what it printed, and whether a program that is there gave nothing usable.
    void list(const QString &program, const QStringList &arguments, std::function<void(const QByteArray &, bool)> done);
    void setError(const QString &id, const QString &error);
    void setAsking(bool asking);
    // Runs `arguments` as root through the password box, reporting under choice `id`.
    void elevated(const QString &id, const QStringList &arguments);
    // Runs `program` with `arguments` as the person (no password box), reporting under choice `id`: the same one-at-a-time rules.
    void run(const QString &id, const QString &program, const QStringList &arguments);
    // The list with the person's own experience in place of the system's answer (N-925a).
    void compose();

    // After a changed AI: forget the person's own earlier pick (it would beat the new one) and open the setup window.
    void afterAiChange();

    QString m_driveOpener = QStringLiteral("nisse-netdrive");
    QStringList m_driveOpenerArgs;
    QString m_lastValue; // the value of the change in flight
    QString m_netOpener = QStringLiteral("/usr/libexec/nisse/nisse-private-network-window");
    QStringList m_netOpenerArgs;
    QString m_aiOpener = QStringLiteral("nisse-welcome");
    QStringList m_aiOpenerArgs = {QStringLiteral("--claude")};
    QString m_choicesProgram;
    QString m_extrasProgram;
    QString m_elevateProgram;
    QString m_eyeProgram;
    QString m_experienceProgram;
    // What the choices engine listed, as it came, and the person's own experience (empty until read or when there is no program).
    QString m_listed;
    QString m_ownExperience;
    bool m_eyeKept = false;
    QString m_choices;
    QString m_extras;
    bool m_choicesFailed = false;
    bool m_extrasFailed = false;
    QString m_busy;
    bool m_asking = false;
    QPointer<QProcess> m_changing;
    QString m_errorId;
    QString m_error;
};
