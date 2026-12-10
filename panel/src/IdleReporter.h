// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

// Tells the quiet updater (nisse-auto-update tick, root) when the person went idle (N-704): KDE's own idle detection is
// only seen inside the session (Plasma does not tell logind), so the panel keeps `$XDG_RUNTIME_DIR/nisse/idle-since`, the
// unix time the person went idle, and removes it when they are back, when the panel quits, and when a panel starts (one that
// crashed or was killed leaves it behind). A session without the file counts as busy.
class IdleReporter
{
public:
    explicit IdleReporter(const QString &path);
    ~IdleReporter();
    IdleReporter(const IdleReporter &) = delete;
    IdleReporter &operator=(const IdleReporter &) = delete;

    // The default file: $XDG_RUNTIME_DIR/nisse/idle-since.
    static QString defaultPath();

    void idleSince(qint64 epoch);
    void active();

private:
    QString m_path;
};
