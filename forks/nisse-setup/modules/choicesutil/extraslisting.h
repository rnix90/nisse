// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QVariantMap>

namespace NisseChoices
{

/**
 * Reads the output of `nisse-extras list` (docs/proprietary-options.md in the nisse repository) into what the wizard's options page shows:
 * a map with `items` (maps with `id`, `title`, `summary`, `source`, `license`, `terms`, `accept`, `warning` (empty when there is none),
 * `reboot`, `installed` and `group` ("extras" or "boards", the menu it is on), in the catalog's order) and `reboot`.
 *
 * A listing with any problem gives no items at all and a reason in `error`: the page would rather show nothing than guess.
 */
QVariantMap parseExtras(const QByteArray &json, QString *error);

/**
 * Reads the progress file `nisse-extras apply` keeps up to date while it works: a map with `finished`, `reboot` and `items` (maps with
 * `id`, `state` ("waiting", "working", "done", "failed" or "cancelled"), `message`, `phase`, `started` and `moved` (unix seconds), `totalBytes` and `doneBytes` (-1 when not known), `stepN` and `stepTotal`, and `log` (the newest lines)). A missing or broken file gives no items and `finished` false.
 */
QVariantMap parseProgress(const QByteArray &json);

/**
 * Asks the running install to stop the item it is working on (N-901l): creates the request file `nisse-extras apply` looks for every second. The
 * folder is made by the system (tmpfiles.d, anyone may create files there), not by this, so without it there is nobody to ask and this says false.
 */
bool writeCancelRequest(const QString &path);

}
