// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QString>

/**
 * The root helper's Unlock with This Computer's Chip (N-518d; Bert, 2026-12-09: a setup page of its own and a Settings
 * section, the passphrase never through the choices engine). nisse-tpm-unlock (in nisse-boot) does the work: `enable` with
 * the disk passphrase on its standard input enrolls the TPM 2.0 chip, adds the crypttab option and rebuilds the initramfs;
 * a wrong passphrase changes nothing.
 */
namespace NisseTpm
{

struct Result {
    bool ok = false;
    /** nisse-tpm-unlock's answer: what was done, or why not, one plain line. */
    QString message;
};

/** Turns the chip unlock on through `program` (nisse-tpm-unlock): two lines on its standard input, the disk `passphrase` and
 *  the `bootPassword` that locks GRUB's editor (without it the chip would open the disk for anyone who can edit the boot
 *  line: review of Milestone 2, finding 8), waited for to the end
 *  (`timeoutMs` -1: it rebuilds the boot images and must never be cut off half way; tests give a short one). */
Result enable(const QString &passphrase, const QString &bootPassword, const QString &program, int timeoutMs = -1);

}
