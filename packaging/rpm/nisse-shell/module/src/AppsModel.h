// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QStringList>

// The Applications column's list (N-940): every application menu entry on the computer, by name, icon on the left, filtered as the person types. Read straight from the
// .desktop files (no menu service), started with `gio launch`, which handles the Exec field codes the way the desktop does.
class AppsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
public:
    enum Roles { NameRole = Qt::UserRole + 1, IconRole, DesktopIdRole, PathRole };
    explicit AppsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    // The folders to read, the person's own first: an earlier folder wins for the same desktop id. Reads them again.
    void setDirectories(const QStringList &dirs);
    Q_INVOKABLE void reload();
    Q_INVOKABLE void launch(int row);
    // What launch(row) runs; empty for a row that does not exist.
    QStringList launchCommand(int row) const;

signals:
    void filterChanged();
    void countChanged();

private:
    struct App
    {
        QString name, genericName, icon, desktopId, path;
    };
    void applyFilter();

    QStringList m_dirs;
    QList<App> m_all;
    QList<App> m_shown;
    QString m_filter;
};
