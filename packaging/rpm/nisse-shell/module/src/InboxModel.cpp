// SPDX-License-Identifier: GPL-2.0-or-later
#include "InboxModel.h"

#include "DBusInboxSource.h"

#include <QJsonDocument>
#include <QJsonObject>

InboxModel::InboxModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void InboxModel::componentComplete()
{
    if (!m_source)
        setSource(new DBusInboxSource(this));
}

void InboxModel::setSource(InboxSource *source)
{
    if (m_source == source)
        return;
    if (m_source)
        disconnect(m_source, nullptr, this, nullptr);
    m_source = source;
    if (m_source)
        connect(m_source, &InboxSource::changed, this, &InboxModel::refresh);
    emit sourceChanged();
    refresh();
}

int InboxModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant InboxModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const Row &r = m_rows[index.row()];
    switch (role) {
    case ItemIdRole: return r.id;
    case SenderRole: return r.sender;
    case SummaryRole: return r.summary;
    case SourceRole: return r.label.isEmpty() ? r.source : r.label;
    case HereRole: return r.label.isEmpty();
    case AtMsRole: return r.atMs;
    case StateRole: return r.state;
    }
    return {};
}

QHash<int, QByteArray> InboxModel::roleNames() const
{
    return {{ItemIdRole, "itemId"}, {SenderRole, "sender"}, {SummaryRole, "summary"}, {SourceRole, "source"}, {AtMsRole, "atMs"}, {StateRole, "state"}, {HereRole, "here"}};
}

void InboxModel::setStates(const QStringList &states)
{
    if (m_states == states)
        return;
    m_states = states;
    emit statesChanged();
    refresh();
}

void InboxModel::refresh()
{
    if (!m_source)
        return;
    m_source->watchMode([this](const QString &mode) {
        if (!mode.isEmpty() && mode != m_watchMode) {
            m_watchMode = mode;
            emit watchModeChanged();
        }
    });
    m_source->listWatched([this](const QStringList &apps) {
        if (apps != m_watched) {
            m_watched = apps;
            emit watchedChanged();
        }
    });
    m_source->list(m_states, [this](const QString &json) {
        QList<Row> rows;
        const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
        if (doc.isArray()) {
            for (const QJsonValue &v : doc.array()) {
                const QJsonObject o = v.toObject();
                if (o.value(QStringLiteral("id")).toString().isEmpty())
                    continue;
                rows.append({o.value(QStringLiteral("id")).toString(), o.value(QStringLiteral("sender")).toString(), o.value(QStringLiteral("summary")).toString(),
                             o.value(QStringLiteral("source")).toString(), o.value(QStringLiteral("state")).toString(), o.value(QStringLiteral("at_ms")).toVariant().toLongLong(), o.value(QStringLiteral("label")).toString()});
            }
        }
        const int before = int(m_rows.size());
        beginResetModel();
        m_rows = rows;
        endResetModel();
        if (before != int(m_rows.size()))
            emit countChanged();
    });
}

void InboxModel::move(int row, const QString &state)
{
    if (!m_source || row < 0 || row >= m_rows.size())
        return;
    m_source->setState(m_rows[row].id, state, [this](bool) { refresh(); });
}

void InboxModel::undo()
{
    if (m_source)
        m_source->undoLast([this](const QString &) { refresh(); });
}

static QString plainAppId(const QString &id)
{
    return id.endsWith(QLatin1String(".desktop")) ? id.chopped(8) : id;
}

void InboxModel::watchApp(const QString &appId)
{
    if (m_source)
        m_source->watchApp(plainAppId(appId), [this](bool) { refresh(); });
}

void InboxModel::unwatchApp(const QString &appId)
{
    if (m_source)
        m_source->unwatchApp(plainAppId(appId), [this](bool) { refresh(); });
}

void InboxModel::allowCloudWatching(bool allow)
{
    if (m_source)
        m_source->setCloudWatching(allow, [this](bool) { refresh(); });
}
