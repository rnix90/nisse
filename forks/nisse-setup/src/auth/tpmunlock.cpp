// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tpmunlock.h"

#include <QProcess>

namespace NisseTpm
{

Result enable(const QString &passphrase, const QString &program, int timeoutMs)
{
    Result r;
    if (passphrase.isEmpty()) {
        r.message = QStringLiteral("Type the disk passphrase.");
        return r;
    }
    QProcess p;
    p.start(program, {QStringLiteral("enable")});
    if (!p.waitForStarted(10000)) {
        r.message = QStringLiteral("The chip unlock helper could not be started.");
        return r;
    }
    p.write(passphrase.toUtf8());
    p.closeWriteChannel();
    // rebuilding the boot images takes a minute or two; cut off half way it would leave a half-made change (review of
    // Milestone 2, finding 9), so production waits to the end
    if (!p.waitForFinished(timeoutMs)) {
        r.message = QStringLiteral("The chip unlock is still running; nothing is known yet.");
        return r;
    }
    const QList<QByteArray> lines = p.readAllStandardOutput().trimmed().split('\n');
    r.message = QString::fromUtf8(lines.last()).trimmed();
    r.ok = p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (!r.ok && r.message.isEmpty())
        r.message = QStringLiteral("The chip unlock did not finish.");
    return r;
}

}
