// SPDX-License-Identifier: GPL-2.0-or-later
#include "IdleReporter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

IdleReporter::IdleReporter(const QString &path)
    : m_path(path)
{
    // a panel that crashed or was killed left its file: a new one starts busy (review N-812d)
    active();
}

IdleReporter::~IdleReporter()
{
    active();
}

QString IdleReporter::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/nisse/idle-since");
}

void IdleReporter::idleSince(qint64 epoch)
{
    const QString dir = QFileInfo(m_path).path();
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QSaveFile file(m_path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QByteArray::number(epoch) + '\n');
        file.commit();
    }
}

void IdleReporter::active()
{
    QFile::remove(m_path);
}
