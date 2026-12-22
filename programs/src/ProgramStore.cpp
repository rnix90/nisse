// SPDX-License-Identifier: GPL-2.0-or-later
#include "ProgramStore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

// Listing runs rpm for every program; one that takes this long is stuck.
static constexpr int LIST_MS = 60000;

ProgramStore::ProgramStore(const QString &program, QObject *parent) : QObject(parent), m_program(program) {}

ProgramStore::~ProgramStore()
{
    // a removal under way may be in the middle of dnf: let it finish, do not wait for it
    if (m_removing && m_removing->state() != QProcess::NotRunning) {
        m_removing->disconnect(this);
        m_removing->setParent(nullptr);
    }
}

void ProgramStore::refresh()
{
    if (m_listing)
        return;
    m_loading = true;
    emit changed();
    auto *process = new QProcess(this);
    m_listing = process;
    auto *patience = new QTimer(process);
    patience->setSingleShot(true);
    connect(patience, &QTimer::timeout, process, &QProcess::kill);
    auto done = [this, process](const QByteArray &out, bool ran) {
        const QJsonDocument doc = QJsonDocument::fromJson(out);
        const bool usable = ran && doc.isObject() && doc.object().value(QStringLiteral("programs")).isArray();
        m_failed = !usable;
        m_programs = usable ? doc.object().value(QStringLiteral("programs")).toArray().toVariantList() : QVariantList();
        m_loading = false;
        emit changed();
        process->deleteLater();
    };
    connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
        done(process->readAllStandardOutput(), status == QProcess::NormalExit && code == 0);
    });
    connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done({}, false);
    });
    patience->start(LIST_MS);
    process->start(m_program, {QStringLiteral("list")});
}

void ProgramStore::setError(const QString &id, const QString &error)
{
    if (id == m_errorId && error == m_error)
        return;
    m_errorId = id;
    m_error = error;
    emit errorChanged();
}

void ProgramStore::remove(const QString &id)
{
    if (!m_busy.isEmpty() || id.isEmpty())
        return;
    m_busy = id;
    emit busyChanged();
    setError({}, {});
    auto *process = new QProcess(this);
    m_removing = process;
    auto done = [this, process, id](const QString &error) {
        if (!error.isEmpty())
            setError(id, error);
        m_busy.clear();
        emit busyChanged();
        process->deleteLater();
        refresh();
    };
    connect(process, &QProcess::finished, this, [this, process, done](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && code == 0) {
            done({});
            return;
        }
        // the program says why on a line of its own, "nisse-programs: ..."; pkexec's 126 and 127 (the box was dismissed, or the password refused) say nothing
        QString why;
        const QByteArray prefix = "nisse-programs: ";
        for (const QByteArray &line : process->readAllStandardError().split('\n')) {
            if (line.startsWith(prefix))
                why = QString::fromUtf8(line.mid(prefix.size())).trimmed();
        }
        done(why.isEmpty() ? tr("Not removed.") : why);
    });
    connect(process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done(QObject::tr("Not removed."));
    });
    // no time limit: dnf may take a while
    process->start(m_program, {QStringLiteral("remove"), id});
}
