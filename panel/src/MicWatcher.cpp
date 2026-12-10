// SPDX-License-Identifier: GPL-2.0-or-later
#include "MicWatcher.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

namespace Mic {

bool inUse(const QByteArray &pwDumpJson)
{
    const QJsonDocument doc = QJsonDocument::fromJson(pwDumpJson);
    if (!doc.isArray())
        return false;
    for (const QJsonValue &value : doc.array()) {
        const QJsonObject node = value.toObject();
        if (node.value(QStringLiteral("type")).toString() != QLatin1String("PipeWire:Interface:Node"))
            continue;
        const QJsonObject info = node.value(QStringLiteral("info")).toObject();
        if (info.value(QStringLiteral("state")).toString() != QLatin1String("running"))
            continue;
        const QJsonObject props = info.value(QStringLiteral("props")).toObject();
        if (props.value(QStringLiteral("media.class")).toString() != QLatin1String("Stream/Input/Audio"))
            continue;
        const QJsonValue loopback = props.value(QStringLiteral("stream.capture.sink"));
        if (loopback.toBool(false) || loopback.toString() == QLatin1String("true"))
            continue;
        return true;
    }
    return false;
}

void check(QObject *context, std::function<void(bool)> done)
{
    auto *process = new QProcess(context);
    auto finish = [process, done](bool ok) {
        const bool busy = ok && inUse(process->readAllStandardOutput());
        process->deleteLater();
        done(busy);
    };
    auto *patience = new QTimer(process);
    patience->setSingleShot(true);
    QObject::connect(patience, &QTimer::timeout, process, &QProcess::kill);
    QObject::connect(process, &QProcess::finished, context, [finish](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit && code == 0);
    });
    QObject::connect(process, &QProcess::errorOccurred, context, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false);
    });
    patience->start(2000);
    process->start(QStringLiteral("pw-dump"), {});
}

}
