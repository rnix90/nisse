// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

/**
 * The root helper's import from another nisse (N-517b, per N-517a; docs/machine-transfer.md in the nisse repository).
 * nisse-machine does the work: `stage --file FILE` with the passphrase on its standard input checks the passphrase (a
 * wrong one or a damaged file stops there and imports nothing), applies the choices, and keeps the file with its
 * passphrase sealed. Setup creates the person's account only when it ends, so everything that needs the account (the apps,
 * the home files, the keys, the wallet) happens at the person's first login (ruling 2026-12-09).
 */
namespace NisseImport
{

struct Result {
    bool ok = false;
    /** Why it failed: one plain line, empty on success. */
    QString message;
    /** What happens now, in words. */
    QString summary;
};

/** `stage`'s answer in words. */
QString summary(const QByteArray &stageJson);

/** Stages `file` with `passphrase` through `program` (nisse-machine), waited for to the end (`timeoutMs` -1; tests give
 *  a short one: a stage still running then is a failure, never a success). */
Result run(const QString &file, const QString &passphrase, const QString &program, int timeoutMs = -1);

}
