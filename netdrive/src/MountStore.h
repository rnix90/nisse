// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QVariantList>

// The network drives the Map Network Drive window shows (N-901q part 2): the list is `nisse-mounts list`, mapping one is `nisse-mounts add` (the password goes in on
// standard input, never on a command line) and disconnecting is `nisse-mounts remove NAME`; the last two ask for a password themselves when they must.
class MountStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList drives READ drives NOTIFY changed)
    // D: to Z: that no mapped drive has.
    Q_PROPERTY(QStringList freeLetters READ freeLetters NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // What went wrong with the last map or disconnect, in a sentence; empty when nothing did.
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit MountStore(const QString &program = QStringLiteral("/usr/bin/nisse-mounts"), QObject *parent = nullptr);
    ~MountStore() override;

    QVariantList drives() const { return m_drives; }
    QStringList freeLetters() const;
    bool failed() const { return m_failed; }
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }

    // What a person typed in the Folder box as a map of kind ("smb" or "nfs"), server and share; empty when it is neither: \\server\share, //server/share,
    // smb://server/share, server:/export or nfs://server/export.
    Q_INVOKABLE static QVariantMap parseFolder(const QString &text);

    Q_INVOKABLE void refresh();
    // Maps `folder` to `letter` ("Z"); a user name makes it a login (the password is then needed too). Says why when it cannot.
    Q_INVOKABLE void map(const QString &letter, const QString &folder, const QString &username, const QString &password, bool readOnly);
    Q_INVOKABLE void disconnectDrive(const QString &name);

signals:
    void changed();
    void busyChanged();
    void errorChanged();
    // A drive was mapped (the letter) or taken away.
    void done();

private:
    void setError(const QString &error);
    void run(const QStringList &args, const QByteArray &input, const QString &failureText);

    QString m_program;
    QVariantList m_drives;
    bool m_failed = false;
    bool m_busy = false;
    QString m_error;
    QPointer<QProcess> m_listing;
};
