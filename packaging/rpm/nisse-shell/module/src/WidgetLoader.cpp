// SPDX-License-Identifier: GPL-2.0-or-later
#include "WidgetLoader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

WidgetLoader::WidgetLoader(QObject *parent)
    : QObject(parent)
{
    m_dirs = {QStringLiteral("/usr/share/nisse/shell/widgets"), QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/nisse/shell/sections/widgets")};
    reload();
}

void WidgetLoader::setDirectories(const QStringList &dirs)
{
    if (m_dirs == dirs)
        return;
    m_dirs = dirs;
    emit directoriesChanged();
    reload();
}

void WidgetLoader::reload()
{
    static const QRegularExpression validId(QStringLiteral("^[a-z0-9][a-z0-9-]*$"));
    QMap<QString, QVariantMap> byId; // later folders replace earlier ones
    QStringList problems;
    for (const QString &dirPath : std::as_const(m_dirs)) {
        const QDir dir(dirPath);
        QSet<QString> idsHere;
        for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            const QString where = folder;
            QFile f(dir.filePath(folder + QStringLiteral("/manifest.json")));
            if (!f.open(QIODevice::ReadOnly))
                continue; // not a widget folder
            QJsonParseError err;
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
            if (err.error != QJsonParseError::NoError || !doc.isObject()) {
                problems << where + QStringLiteral(": the manifest is not valid JSON");
                continue;
            }
            const QJsonObject o = doc.object();
            const QString id = o.value(QStringLiteral("id")).toString();
            const QString title = o.value(QStringLiteral("title")).toString().trimmed();
            const QString main = o.value(QStringLiteral("main")).toString(QStringLiteral("Widget.qml"));
            if (id.isEmpty()) {
                problems << where + QStringLiteral(": the manifest has no id");
                continue;
            }
            if (!validId.match(id).hasMatch()) {
                problems << where + QStringLiteral(": the id \"") + id + QStringLiteral("\" may only use lower case letters, digits and dashes");
                continue;
            }
            if (title.isEmpty()) {
                problems << where + QStringLiteral(": the manifest has no title");
                continue;
            }
            const QString root = QFileInfo(dir.filePath(folder)).canonicalFilePath();
            const QString mainPath = QFileInfo(root + QLatin1Char('/') + main).canonicalFilePath();
            if (mainPath.isEmpty() || !mainPath.startsWith(root + QLatin1Char('/'))) {
                problems << where + QStringLiteral(": the main file \"") + main + QStringLiteral("\" is missing or outside the widget's folder");
                continue;
            }
            if (idsHere.contains(id)) {
                problems << where + QStringLiteral(": another widget in this folder already has the id ") + id;
                continue;
            }
            idsHere.insert(id);
            byId.insert(id, QVariantMap{{QStringLiteral("id"), id},
                                       {QStringLiteral("title"), title},
                                       {QStringLiteral("order"), o.value(QStringLiteral("order")).toInt(100)},
                                       {QStringLiteral("enabledByDefault"), o.value(QStringLiteral("enabledByDefault")).toBool(true)},
                                       {QStringLiteral("main"), QUrl::fromLocalFile(mainPath).toString()},
                                       {QStringLiteral("dir"), root}});
        }
    }
    QList<QVariantMap> list = byId.values();
    std::sort(list.begin(), list.end(), [](const QVariantMap &a, const QVariantMap &b) {
        const int oa = a.value(QStringLiteral("order")).toInt(), ob = b.value(QStringLiteral("order")).toInt();
        return oa != ob ? oa < ob : a.value(QStringLiteral("id")).toString() < b.value(QStringLiteral("id")).toString();
    });
    m_widgets.clear();
    for (const QVariantMap &m : std::as_const(list))
        m_widgets.append(m);
    m_problems = problems;
    emit changed();
}
