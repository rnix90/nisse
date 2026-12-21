// SPDX-License-Identifier: GPL-2.0-or-later
#include "ChoiceStore.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

// A listing runs every status command of every choice; one that takes this long is stuck.
static constexpr int LIST_MS = 30000;

ChoiceStore::ChoiceStore(const QString &choices, const QString &extras, const QString &elevate, const QString &eye,
                         QObject *parent)
    : QObject(parent), m_choicesProgram(choices), m_extrasProgram(extras), m_elevateProgram(elevate), m_eyeProgram(eye)
{
}

ChoiceStore::~ChoiceStore()
{
    // A change under way runs as root and may be installing something: it cannot be killed from here, and destroying
    // its process object would wait for it. Let go of both; the panel is closing.
    if (m_changing && m_changing->state() != QProcess::NotRunning) {
        m_changing->disconnect(this);
        m_changing->setParent(nullptr);
    }
}

void ChoiceStore::list(const QString &program, const QStringList &arguments,
                       std::function<void(const QByteArray &, bool)> done)
{
    auto *process = new QProcess(this);
    auto *patience = new QTimer(process);
    patience->setSingleShot(true);
    connect(patience, &QTimer::timeout, process, &QProcess::kill);
    connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
        const bool ran = status == QProcess::NormalExit && code == 0;
        done(ran ? process->readAllStandardOutput() : QByteArray(), !ran);
        process->deleteLater();
    });
    connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError error) {
        // A program that is not there is not a failure: there is nothing to show.
        if (error == QProcess::FailedToStart) {
            done({}, false);
            process->deleteLater();
        }
    });
    patience->start(LIST_MS);
    process->start(program, arguments);
}

void ChoiceStore::refresh()
{
    // every stage (N-901d): the first-boot questions list "firstboot" only, and Settings also shows what is Settings-only
    list(m_choicesProgram, {"list", "--json"}, [this](const QByteArray &out, bool failed) {
        const bool usable = QJsonDocument::fromJson(out).isArray();
        m_choicesFailed = failed || (!out.isEmpty() && !usable);
        m_choices = usable ? QString::fromUtf8(out) : QString();
        emit changed();
    });
    list(m_extrasProgram, {"list"}, [this](const QByteArray &out, bool failed) {
        const bool usable = QJsonDocument::fromJson(out).object().contains(QStringLiteral("items"));
        m_extrasFailed = failed || (!out.isEmpty() && !usable);
        m_extras = usable ? QString::fromUtf8(out) : QString();
        emit changed();
        emit extrasListed();
    });
    list(m_eyeProgram, {"files"}, [this](const QByteArray &out, bool) {
        m_eyeKept = out.trimmed() == "kept";
        emit changed();
    });
}

void ChoiceStore::setError(const QString &id, const QString &error)
{
    if (id == m_errorId && error == m_error)
        return;
    m_errorId = id;
    m_error = error;
    emit errorChanged();
}

void ChoiceStore::setAsking(bool asking)
{
    if (asking == m_asking)
        return;
    m_asking = asking;
    emit askingChanged();
}

void ChoiceStore::change(const QString &id, const QString &value)
{
    elevated(id, {m_choicesProgram, "change", id, value});
}

void ChoiceStore::removeEye()
{
    elevated(QStringLiteral("eye"), {m_eyeProgram, "remove"});
}

void ChoiceStore::elevated(const QString &id, const QStringList &arguments)
{
    if (!m_busy.isEmpty())
        return;
    m_busy = id;
    emit busyChanged();
    setError({}, {});
    setAsking(true);

    auto *process = new QProcess(this);
    m_changing = process;
    auto done = [this, process, id](const QString &error) {
        if (!error.isEmpty())
            setError(id, error);
        setAsking(false);
        m_busy.clear();
        emit busyChanged();
        refresh();
        process->deleteLater();
    };
    connect(process, &QProcess::finished, this, [this, process, done](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && code == 0) {
            done({});
            return;
        }
        // The engine says why on a line of its own. pkexec's 126 and 127 (the box was dismissed, or the password
        // refused) cannot be told apart and have no such line.
        QString why;
        for (const QByteArray &line : process->readAllStandardError().split('\n')) {
            if (line.startsWith("error: "))
                why = QString::fromUtf8(line.mid(7)).trimmed();
        }
        if (why == QLatin1String("another change is being made"))
            why = tr("Another change is running.");
        done(why.isEmpty() ? tr("Not changed.") : why);
    });
    connect(process, &QProcess::errorOccurred, this, [this, done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done(tr("Not changed."));
    });
    // the program's first words: it is running as root, so the box has been answered
    connect(process, &QProcess::readyReadStandardOutput, this, [this] { setAsking(false); });
    // no time limit: an answer may install software
    process->start(m_elevateProgram, arguments);
}
