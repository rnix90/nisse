// SPDX-License-Identifier: GPL-2.0-or-later
#include "UpdateOffer.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace {
const qint64 kADay = 86400;

// The last `key=` value of a key=value file; empty when there is none.
QString value(const QString &path, const QString &key)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    QString found;
    const QString prefix = key + QLatin1Char('=');
    for (const QByteArray &line : file.readAll().split('\n')) {
        const QString text = QString::fromUtf8(line).trimmed();
        if (text.startsWith(prefix))
            found = text.mid(prefix.size());
    }
    return found;
}
}

UpdateOffer::UpdateOffer(const QString &available, const QString &state, const QString &memory)
    : m_available(available)
    , m_state(state)
    , m_memory(memory.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation)
                                      + QStringLiteral("/nisse/update-offer")
                                : memory)
{
}

qint64 UpdateOffer::now() const
{
    return m_clock ? m_clock() : QDateTime::currentSecsSinceEpoch();
}

int UpdateOffer::waiting() const
{
    bool ok = false;
    const int n = value(m_available, QStringLiteral("other")).toInt(&ok);
    return ok && n > 0 ? n : 0;
}

bool UpdateOffer::due() const
{
    if (waiting() == 0)
        return false;
    const QString state = value(m_state, QStringLiteral("state"));
    if (state == QLatin1String("running") || state == QLatin1String("pending-verify"))
        return false;
    bool ok = false;
    const qint64 last = value(m_memory, QStringLiteral("offered-at")).toLongLong(&ok);
    return !ok || now() - last >= kADay;
}

void UpdateOffer::offered()
{
    QDir().mkpath(QFileInfo(m_memory).path());
    QFile file(m_memory);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write("offered-at=" + QByteArray::number(now()) + '\n');
}

QStringList UpdateOffer::installCommand()
{
    return {QStringLiteral("pkexec"), QStringLiteral("/usr/bin/nisse-apply-updates"), QStringLiteral("run")};
}
