// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QVariantList>

// The programs the Installed Programs window shows (N-925h): the list comes from `nisse-programs list`, and a removal is `nisse-programs remove ID`, which asks for a
// password itself when it must. One removal at a time.
class ProgramStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList programs READ programs NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    // The list could not be read (the program is missing, failed or printed nonsense).
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
    // The id being removed; empty when nothing is.
    Q_PROPERTY(QString busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString errorId READ errorId NOTIFY errorChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit ProgramStore(const QString &program = QStringLiteral("/usr/bin/nisse-programs"), QObject *parent = nullptr);
    ~ProgramStore() override;

    QVariantList programs() const { return m_programs; }
    bool loading() const { return m_loading; }
    bool failed() const { return m_failed; }
    QString busy() const { return m_busy; }
    QString errorId() const { return m_errorId; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void remove(const QString &id);

signals:
    void changed();
    void busyChanged();
    void errorChanged();

private:
    void setError(const QString &id, const QString &error);

    QString m_program;
    QVariantList m_programs;
    bool m_loading = false;
    bool m_failed = false;
    QString m_busy;
    QString m_errorId;
    QString m_error;
    QPointer<QProcess> m_listing;
    QPointer<QProcess> m_removing;
};
