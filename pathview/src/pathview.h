// SPDX-License-Identifier: GPL-2.0-or-later
// libnisse-pathview (N-925j, docs/experiences.md decision 4): the one translation between real paths and Windows-style text, so the panel, kf6-kio (the folder bar
// and the file dialogs) and Dolphin (titles and tooltips) say the same thing. The system always works with real paths; this only changes what a person reads and types,
// and only for the Windows-like experience. For the Unix-like one nothing here changes anything.
#pragma once

#include <QByteArray>
#include <QChar>
#include <QString>
#include <QVector>

#if defined(NISSE_PATHVIEW_STATIC)
#define NISSE_PATHVIEW_EXPORT
#elif defined(NISSE_PATHVIEW_BUILD)
#define NISSE_PATHVIEW_EXPORT Q_DECL_EXPORT
#else
#define NISSE_PATHVIEW_EXPORT Q_DECL_IMPORT
#endif

namespace Nisse
{
namespace PathView
{
// A drive: its letter and where it is mounted. C: is "/".
struct Drive
{
    QChar letter;
    QString mount;
};

// The drives from `nisse-drive-letters list`: one per line, "D: Data (D:) /mnt/data". Lines that do not fit are skipped.
NISSE_PATHVIEW_EXPORT QVector<Drive> parseDrives(const QByteArray &output);

// A real absolute path as Windows-style text: /home/me/x is C:\Users\me\x, a path under a mount has that drive's letter, anything else is on C:. The folder "This PC" in the
// home folder is just This PC. Anything that is not an absolute path (a relative path, a URL, text with a drive letter already) is returned unchanged.
NISSE_PATHVIEW_EXPORT QString windowsPath(const QString &path, const QString &home, const QVector<Drive> &drives);

// What a person typed, as a real path: C:\Users\me\x, D:\, c:/etc, This PC. Anything that is not Windows-style text for a drive that exists (an unknown letter, a real path,
// a URL) is returned unchanged.
NISSE_PATHVIEW_EXPORT QString realPath(const QString &typed, const QString &home, const QVector<Drive> &drives);

// The person's own view: which experience they are in, and the drives. Only the Windows-like experience changes anything.
class NISSE_PATHVIEW_EXPORT View
{
public:
    struct Sources
    {
        QString userExperience;    // ~/.config/nisse/experience
        QString systemExperience;  // /etc/nisse/experience
        QString home;              // the person's home folder
        QString drivesProgram;     // nisse-drive-letters, run with "list"; empty or failing leaves C: and the home folder
    };

    explicit View(const Sources &sources);

    // The view of this process: the real files and program, read the first time it is asked for. NISSE_PATHVIEW_EXPERIENCE (a word) and NISSE_PATHVIEW_DRIVES (a program)
    // stand in for them in tests.
    static View &instance();

    bool active() const { return m_active; }
    // Looks at the experience and the drives again (the experience can change while a program runs).
    void reload();

    QString toWindows(const QString &path) const;
    QString toReal(const QString &typed) const;

private:
    Sources m_sources;
    bool m_active = false;
    QVector<Drive> m_drives;
};
}
}
