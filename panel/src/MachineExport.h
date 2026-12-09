// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QString>
class MachineExport : public QObject
{
    Q_OBJECT
public:
    explicit MachineExport(const QString &program = QStringLiteral("/usr/bin/nisse-machine"), QObject *parent = nullptr);
    Q_INVOKABLE QString start(const QString &file, const QString &passphrase, const QString &again);
    static QString suggestedFolder(const QString &mediaRoot, const QString &fallback);
signals:
    void finished(bool ok, const QString &summary);
private:
    QString m_program;
};
