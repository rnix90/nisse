// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantList>

// The Actions column's widgets (N-940): each is a folder with a manifest.json {id, title, order, enabledByDefault, main} and its QML. The shipped ones are in
// /usr/share/nisse/shell/widgets, the person's (and what "Change This" makes) in their data folder; a later folder's widget replaces an earlier one with the same id. A folder
// that cannot be used is left out with a reason in problems(), so one bad widget never takes the column down.
class WidgetLoader : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The folders read, shipped first, the person's after (they win); tests set it
    Q_PROPERTY(QStringList directories READ directories WRITE setDirectories NOTIFY directoriesChanged)
public:
    explicit WidgetLoader(QObject *parent = nullptr);

    Q_INVOKABLE QVariantList widgets() const { return m_widgets; }
    Q_INVOKABLE QStringList problems() const { return m_problems; }
    Q_INVOKABLE void reload();
    void setDirectories(const QStringList &dirs);
    QStringList directories() const { return m_dirs; }

signals:
    void changed();
    void directoriesChanged();

private:
    QStringList m_dirs;
    QVariantList m_widgets;
    QStringList m_problems;
};
