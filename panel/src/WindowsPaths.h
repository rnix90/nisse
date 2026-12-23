// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "pathview.h"

#include <QObject>
#include <QString>
#include <QVector>

// Windows-style paths in the AI's replies (N-925e, docs/experiences.md decision 5): for a person in the Windows-like Experience the panel says
// C:\Users\you\Documents, which is /home/you/Documents. The AI always works with the real path; this only changes what is drawn. In the Unix-like Experience
// (or when the programs that say which experience it is cannot be asked) nothing is changed.
class WindowsPaths : public QObject
{
    Q_OBJECT
    // The person's experience is the Windows-like one, so replies are translated.
    Q_PROPERTY(bool active READ active NOTIFY changed)
    // The first look at the experience has finished (either way).
    Q_PROPERTY(bool ready READ ready NOTIFY changed)

public:
    // the drive type and the path translation are libnisse-pathview's (N-925j); this class adds the prose around them
    using Drive = Nisse::PathView::Drive;

    explicit WindowsPaths(const QString &experience = QStringLiteral("/usr/bin/nisse-experience"),
                          const QString &drives = QStringLiteral("/usr/bin/nisse-drive-letters"), const QString &home = QString(), QObject *parent = nullptr);

    bool active() const { return m_active; }
    bool ready() const { return m_ready; }

    // Looks again at the experience and the drives (at start, and when the panel comes out).
    Q_INVOKABLE void refresh();
    // The reply as the person is shown it.
    Q_INVOKABLE QString annotate(const QString &text) const;

    // The translation itself: prose gets each real path said both ways the first time and the Windows way after; code (fenced or in backticks) is left as written.
    static QString translate(const QString &text, const QString &home, const QVector<Drive> &drives);
    // One path as a Windows path.
    static QString windowsPath(const QString &path, const QString &home, const QVector<Drive> &drives);
    // The drives from `nisse-drive-letters list`: one per line, "C: Local Disk (C:) /".
    static QVector<Drive> parseDrives(const QByteArray &output);

signals:
    void changed();

private:
    void run(const QString &program, const QStringList &arguments, std::function<void(const QByteArray &, bool)> done);

    QString m_experience;
    QString m_drives;
    QString m_home;
    bool m_active = false;
    bool m_ready = false;
    QVector<Drive> m_driveList;
};
