// SPDX-License-Identifier: GPL-2.0-or-later
#include "AppsModel.h"

#include <KConfigGroup>
#include <KDesktopFile>
#include <QDir>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>

AppsModel::AppsModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_dirs(QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
{
    reload();
}

int AppsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_shown.size());
}

QVariant AppsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_shown.size())
        return {};
    const App &a = m_shown[index.row()];
    switch (role) {
    case NameRole:
    case Qt::DisplayRole:
        return a.name;
    case IconRole:
    case Qt::DecorationRole:
        return a.icon;
    case DesktopIdRole:
        return a.desktopId;
    case PathRole:
        return a.path;
    }
    return {};
}

QHash<int, QByteArray> AppsModel::roleNames() const
{
    return {{NameRole, "name"}, {IconRole, "icon"}, {DesktopIdRole, "desktopId"}, {PathRole, "path"}};
}

void AppsModel::setDirectories(const QStringList &dirs)
{
    m_dirs = dirs;
    reload();
}

void AppsModel::reload()
{
    QList<App> found;
    QSet<QString> seen;
    for (const QString &dirPath : std::as_const(m_dirs)) {
        const QDir dir(dirPath);
        const QStringList files = dir.entryList({QStringLiteral("*.desktop")}, QDir::Files, QDir::Name);
        for (const QString &file : files) {
            if (seen.contains(file))
                continue;
            seen.insert(file); // an earlier folder wins, even when its entry is one that is not shown (a person hiding a system entry)
            const QString path = dir.filePath(file);
            KDesktopFile df(path);
            KConfigGroup g = df.desktopGroup();
            if (!g.exists() || g.readEntry("Type") != QLatin1String("Application") || g.readEntry("NoDisplay", false) || g.readEntry("Hidden", false))
                continue;
            const QStringList only = g.readXdgListEntry("OnlyShowIn");
            const QStringList not_ = g.readXdgListEntry("NotShowIn");
            if ((!only.isEmpty() && !only.contains(QLatin1String("KDE"))) || not_.contains(QLatin1String("KDE")))
                continue;
            const QString name = g.readEntry("Name");
            if (name.isEmpty())
                continue;
            found.append({name, g.readEntry("GenericName"), g.readEntry("Icon"), file, path});
        }
    }
    std::sort(found.begin(), found.end(), [](const App &a, const App &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    beginResetModel();
    m_all = found;
    endResetModel();
    applyFilter();
}

void AppsModel::setFilter(const QString &filter)
{
    if (m_filter == filter)
        return;
    m_filter = filter;
    emit filterChanged();
    applyFilter();
}

void AppsModel::applyFilter()
{
    const int before = int(m_shown.size());
    QList<App> shown;
    const QString needle = m_filter.trimmed();
    for (const App &a : std::as_const(m_all))
        if (needle.isEmpty() || a.name.contains(needle, Qt::CaseInsensitive) || a.genericName.contains(needle, Qt::CaseInsensitive))
            shown.append(a);
    beginResetModel();
    m_shown = shown;
    endResetModel();
    if (before != int(m_shown.size()))
        emit countChanged();
}

QStringList AppsModel::launchCommand(int row) const
{
    if (row < 0 || row >= m_shown.size())
        return {};
    return {QStringLiteral("gio"), QStringLiteral("launch"), m_shown[row].path};
}

void AppsModel::launch(int row)
{
    const QStringList cmd = launchCommand(row);
    if (!cmd.isEmpty())
        QProcess::startDetached(cmd.first(), cmd.mid(1));
}
