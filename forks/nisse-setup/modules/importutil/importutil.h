// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <qqmlintegration.h>

/**
 * Import From Another nisse (N-517b, per N-517a): the page after the keyboard page takes a file made by Export This Machine and
 * its passphrase, and the root helper (the KAuth action `org.nisse.setup.importmachine`) fills in the choices and keeps the
 * file for the person's first login, where the apps, keys, settings and passwords come in.
 */
class ImportUtil : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /** True while the import runs (installing the apps takes minutes). */
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    /** Why the import failed, one plain line; empty when it did not or has not. */
    Q_PROPERTY(QString error READ error NOTIFY changed)
    /** What was imported and what was not, in words, once it is done. */
    Q_PROPERTY(QString summary READ summary NOTIFY changed)

public:
    explicit ImportUtil(QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QString error() const { return m_error; }
    QString summary() const { return m_summary; }

    /** Where to look first: a USB stick under /run/media when one is in, else the root of the file system. */
    Q_INVOKABLE QString suggestedFolder() const;
    /** Imports `file` with `passphrase`, in the background. */
    Q_INVOKABLE void start(const QString &file, const QString &passphrase);

Q_SIGNALS:
    void changed();

private:
    bool m_busy = false;
    QString m_error;
    QString m_summary;
};
