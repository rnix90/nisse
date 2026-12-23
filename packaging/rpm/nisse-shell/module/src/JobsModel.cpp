// SPDX-License-Identifier: GPL-2.0-or-later
#include "JobsModel.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QJsonDocument>
#include <QJsonObject>

JobsModel::JobsModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_timer.setInterval(30000);
    connect(&m_timer, &QTimer::timeout, this, &JobsModel::refresh);
}

void JobsModel::componentComplete()
{
    refresh();
    m_timer.start();
}

int JobsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_jobs.size());
}

QVariant JobsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_jobs.size())
        return {};
    const Job &j = m_jobs[index.row()];
    switch (role) {
    case NameRole: return j.name;
    case PurposeRole: return j.purpose;
    case ScheduleRole: return j.schedule;
    case StatusRole: return j.status;
    case FailedRole: return j.failed;
    }
    return {};
}

QHash<int, QByteArray> JobsModel::roleNames() const
{
    return {{NameRole, "name"}, {PurposeRole, "purpose"}, {ScheduleRole, "schedule"}, {StatusRole, "status"}, {FailedRole, "failed"}};
}

QList<JobsModel::Job> JobsModel::parse(const QStringList &raw)
{
    QList<Job> out;
    for (const QString &text : raw) {
        const QJsonObject o = QJsonDocument::fromJson(text.toUtf8()).object();
        const QString name = o.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            continue;
        Job j{name, o.value(QStringLiteral("purpose")).toString(), o.value(QStringLiteral("schedule")).toString(), QStringLiteral("Not run yet."), false};
        const QJsonObject last = o.value(QStringLiteral("last")).toObject();
        if (!last.isEmpty()) {
            if (last.value(QStringLiteral("result")).toString() == QLatin1String("ok")) {
                j.status = QStringLiteral("Last run worked.");
            } else {
                j.status = QStringLiteral("Last run failed (exit %1).").arg(last.value(QStringLiteral("exit")).toInt());
                j.failed = true;
            }
        }
        out.append(j);
    }
    return out;
}

void JobsModel::setJobs(const QList<Job> &jobs)
{
    const int before = int(m_jobs.size());
    beginResetModel();
    m_jobs = jobs;
    endResetModel();
    if (before != int(m_jobs.size()))
        emit countChanged();
}

void JobsModel::refresh()
{
    const QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.nisse.Daemon1"), QStringLiteral("/org/nisse/Daemon1"), QStringLiteral("org.nisse.Daemon1"), QStringLiteral("ListJobs"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QStringList> reply = *watcher;
        setJobs(reply.isError() ? QList<Job>() : parse(reply.value()));
        watcher->deleteLater();
    });
}
