// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QQmlParserStatus>
#include <QTimer>

// The AI's quiet jobs for the Automations widget (N-940): the daemon's ListJobs (N-701), one JSON object per string. Read-only here; stopping a job stays in the panel's Settings.
class JobsModel : public QAbstractListModel, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles { NameRole = Qt::UserRole + 1, PurposeRole, ScheduleRole, StatusRole, FailedRole };
    struct Job
    {
        QString name, purpose, schedule, status;
        bool failed = false;
    };
    explicit JobsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void classBegin() override {}
    void componentComplete() override; // in QML: ask the daemon now and every half minute
    int count() const { return int(m_jobs.size()); }

    static QList<Job> parse(const QStringList &raw);
    void setJobs(const QList<Job> &jobs);
    Q_INVOKABLE void refresh();

signals:
    void countChanged();

private:
    QList<Job> m_jobs;
    QTimer m_timer;
};
