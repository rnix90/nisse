// SPDX-License-Identifier: GPL-2.0-or-later
#include "ChoiceStore.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

// A listing runs every status command of every choice; one that takes this long is stuck.
static constexpr int LIST_MS = 30000;

ChoiceStore::ChoiceStore(const QString &choices, const QString &extras, const QString &elevate, const QString &eye,
                         const QString &experience, QObject *parent)
    : QObject(parent)
    , m_choicesProgram(choices)
    , m_extrasProgram(extras)
    , m_elevateProgram(elevate)
    , m_eyeProgram(eye)
    , m_experienceProgram(experience)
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
        m_listed = usable ? QString::fromUtf8(out) : QString();
        compose();
    });
    // the experience is each person's own: what the engine lists is the system's answer (N-925a)
    list(m_experienceProgram, {"status"}, [this](const QByteArray &out, bool) {
        m_ownExperience = QString::fromUtf8(out).trimmed();
        compose();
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

void ChoiceStore::compose()
{
    QString text = m_listed;
    if (!text.isEmpty() && !m_ownExperience.isEmpty()) {
        QJsonArray array = QJsonDocument::fromJson(text.toUtf8()).array();
        bool patched = false;
        for (int i = 0; i < array.size(); ++i) {
            QJsonObject entry = array[i].toObject();
            if (entry.value(QStringLiteral("id")).toString() != QLatin1String("experience"))
                continue;
            entry.insert(QStringLiteral("current"), m_ownExperience);
            entry.insert(QStringLiteral("effective"), m_ownExperience);
            array[i] = entry;
            patched = true;
        }
        if (patched)
            text = QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
    }
    m_choices = text;
    emit changed();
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
    // the experience is the person's own: no password box, no root (N-925a)
    if (id == QLatin1String("experience")) {
        run(id, m_experienceProgram, {QStringLiteral("set"), value});
        return;
    }
    m_lastValue = value;
    elevated(id, {m_choicesProgram, "change", id, value});
}

void ChoiceStore::setAiOpener(const QString &program, const QStringList &arguments)
{
    m_aiOpener = program;
    m_aiOpenerArgs = arguments;
}

void ChoiceStore::openNetworkDrives()
{
    QProcess::startDetached(m_driveOpener, m_driveOpenerArgs);
}

void ChoiceStore::setDriveOpener(const QString &program, const QStringList &arguments)
{
    m_driveOpener = program;
    m_driveOpenerArgs = arguments;
}

void ChoiceStore::setNetworkOpener(const QString &program, const QStringList &arguments)
{
    m_netOpener = program;
    m_netOpenerArgs = arguments;
}

void ChoiceStore::afterAiChange()
{
    // the person's own pick (and the backends file the picker made from a template) beat the system's: with the system's pick just changed they would hide it.
    // A backends file the person wrote has no template line and is never touched.
    const QByteArray xdg = qgetenv("XDG_CONFIG_HOME");
    const QString dir = (xdg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config") : QString::fromLocal8Bit(xdg)) + QStringLiteral("/nisse");
    QFile::remove(dir + QStringLiteral("/provider"));
    QFile backends(dir + QStringLiteral("/backends.toml"));
    if (backends.open(QIODevice::ReadOnly)) {
        const bool ours = backends.readAll().contains("nisse-provider-template");
        backends.close();
        if (ours)
            backends.remove();
    }
    QProcess::startDetached(m_aiOpener, m_aiOpenerArgs);
}

void ChoiceStore::removeEye()
{
    elevated(QStringLiteral("eye"), {m_eyeProgram, "remove"});
}

void ChoiceStore::elevated(const QString &id, const QStringList &arguments)
{
    run(id, m_elevateProgram, arguments);
}

void ChoiceStore::run(const QString &id, const QString &program, const QStringList &arguments)
{
    if (!m_busy.isEmpty())
        return;
    m_busy = id;
    emit busyChanged();
    setError({}, {});
    // only a change through the password box can be waiting on it
    setAsking(program == m_elevateProgram);

    auto *process = new QProcess(this);
    m_changing = process;
    auto done = [this, process, id](const QString &error) {
        if (!error.isEmpty())
            setError(id, error);
        else if (id == QLatin1String("provider"))
            afterAiChange();
        else if (id == QLatin1String("private-network") && m_lastValue != QLatin1String("none"))
            QProcess::startDetached(m_netOpener, m_netOpenerArgs);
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
    process->start(program, arguments);
}
