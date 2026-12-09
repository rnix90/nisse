// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QString>

/**
 * The root helper's import from another nisse (N-517b, per N-517a; docs/superpowers/plans/2026-12-09-stages-6-7.md in the nisse
 * repository). nisse-machine does the work: `stage --file FILE` with the passphrase on its standard input (a wrong passphrase
 * or a damaged file stops there and imports nothing), then `finish --user NAME` into the person's account, which the
 * installer made before this setup runs. The passwords are sealed for the person's first login (Bert, 2026-12-09).
 */
namespace NisseImport
{

struct Result {
    bool ok = false;
    /** Why it failed: one plain line, empty on success. */
    QString message;
    /** What was imported and what was not, in words. */
    QString summary;
};

/** The person's account in `getent passwd` text: the lowest uid from 1000 below 60000 with a login shell. Empty if none. */
QString personAccount(const QString &passwd);

/** `finish`'s report in words. */
QString summary(const QByteArray &finishJson);

/** Stages `file` with `passphrase`, then finishes into the person's account. */
Result run(const QString &file, const QString &passphrase, const QString &program, const QString &passwd);

}
