// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

#include "importutil.h"

#include <KAuth/Action>
#include <KAuth/ExecuteJob>

#include <QDir>
#include <QGuiApplication>
#include <QWindow>

using namespace Qt::StringLiterals;

ImportUtil::ImportUtil(QObject *parent)
    : QObject(parent)
{
}

QString ImportUtil::suggestedFolder() const
{
    // /run/media/ACCOUNT/LABEL: the first stick, whoever's session mounted it
    const QDir media(u"/run/media"_s);
    for (const QString &account : media.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QDir mine(media.filePath(account));
        const QStringList sticks = mine.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        if (!sticks.isEmpty())
            return mine.filePath(sticks.first());
    }
    return u"/"_s;
}

void ImportUtil::start(const QString &file, const QString &passphrase)
{
    if (m_busy)
        return;
    m_busy = true;
    m_error.clear();
    m_summary.clear();
    Q_EMIT changed();

    QList<QWindow *> windows = QGuiApplication::topLevelWindows();
    KAuth::Action action(u"org.nisse.setup.importmachine"_s);
    action.setParentWindow(windows.isEmpty() ? nullptr : windows.first());
    action.setHelperId(u"org.nisse.setup"_s);
    action.setArguments({{u"file"_s, file}, {u"passphrase"_s, passphrase}});
    // decrypting a large file takes a while; the apps come in at the first login
    action.setTimeout(600 * 1000);
    KAuth::ExecuteJob *job = action.execute();
    connect(job, &KAuth::ExecuteJob::result, this, [this, job]() {
        if (job->error() == 0) {
            m_summary = job->data().value(u"summary"_s).toString();
        } else {
            m_error = job->errorString().isEmpty() ? u"The import did not finish."_s : job->errorString();
        }
        m_busy = false;
        Q_EMIT changed();
    });
    job->start();
}
