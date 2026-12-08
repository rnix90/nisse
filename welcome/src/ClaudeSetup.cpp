// SPDX-License-Identifier: GPL-2.0-or-later
#include "ClaudeSetup.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

ClaudeSetup::ClaudeSetup(QObject *parent)
    : QObject(parent)
    , m_state(QStringLiteral("checking"))
{
}

ClaudeSetup::~ClaudeSetup()
{
    killAndForget(m_status);
    killAndForget(m_fetch);
    killAndForget(m_login);
    killAndForget(m_logout);
}

QString ClaudeSetup::findClaude()
{
    const QByteArray forced = qgetenv("NISSE_CLAUDE");
    if (!forced.isEmpty()) {
        return QFileInfo(QString::fromLocal8Bit(forced)).isExecutable() ? QString::fromLocal8Bit(forced) : QString();
    }
    const QString mine = QDir::homePath() + QStringLiteral("/.local/bin/claude");
    if (QFileInfo(mine).isExecutable()) {
        return mine;
    }
    return QStandardPaths::findExecutable(QStringLiteral("claude"));
}

QString ClaudeSetup::fetchProgram()
{
    const QByteArray forced = qgetenv("NISSE_FETCH_CLAUDE");
    return forced.isEmpty() ? QStringLiteral("nisse-fetch-claude") : QString::fromLocal8Bit(forced);
}

int ClaudeSetup::step() const
{
    if (m_state == QLatin1String("signed-in")) {
        return 3;
    }
    if (m_state == QLatin1String("signed-out") || m_state == QLatin1String("signing-in") || m_state == QLatin1String("wrong-code")) {
        return 2;
    }
    if (m_state == QLatin1String("failed")) {
        return findClaude().isEmpty() ? 1 : 2;
    }
    return 1;
}

bool ClaudeSetup::busy() const
{
    return m_state == QLatin1String("checking") || m_state == QLatin1String("installing");
}

void ClaudeSetup::setState(const QString &state, const QString &message, const QString &detail)
{
    const bool messageChange = (message != m_message) || (detail != m_detail);
    m_message = message;
    m_detail = detail;
    if (state != m_state) {
        m_state = state;
        Q_EMIT stateChanged();
    }
    if (messageChange) {
        Q_EMIT messageChanged();
    }
}

void ClaudeSetup::setStage(const QString &stage)
{
    if (stage != m_stage) {
        m_stage = stage;
        Q_EMIT stageChanged();
    }
}

void ClaudeSetup::setAccount(const QString &account)
{
    if (account != m_account) {
        m_account = account;
        Q_EMIT accountChanged();
    }
}

void ClaudeSetup::killAndForget(QProcess *&p)
{
    if (!p) {
        return;
    }
    p->disconnect(this);
    if (p->state() != QProcess::NotRunning) {
        p->kill();
        p->waitForFinished(2000);
    }
    p->deleteLater();
    p = nullptr;
}

void ClaudeSetup::refresh()
{
    killAndForget(m_status);
    setState(QStringLiteral("checking"));
    const QString claude = findClaude();
    if (claude.isEmpty()) {
        setAccount(QString());
        setState(QStringLiteral("missing"));
        return;
    }
    m_status = new QProcess(this);
    auto *limit = new QTimer(m_status);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, m_status, [p = m_status] { p->kill(); });
    connect(m_status, &QProcess::finished, this, [this] {
        const QByteArray out = m_status->readAllStandardOutput();
        const QJsonObject o = QJsonDocument::fromJson(out).object();
        if (!o.contains(QStringLiteral("loggedIn"))) {
            setAccount(QString());
            setState(QStringLiteral("failed"), tr("Could not read whether Claude Code is signed in."), QString::fromUtf8(out.right(400)));
            return;
        }
        if (o.value(QStringLiteral("loggedIn")).toBool()) {
            QString who = o.value(QStringLiteral("email")).toString();
            if (who.isEmpty()) {
                who = o.value(QStringLiteral("account")).toObject().value(QStringLiteral("email")).toString();
            }
            setAccount(who);
            setState(QStringLiteral("signed-in"));
        } else {
            setAccount(QString());
            setState(QStringLiteral("signed-out"));
        }
    });
    connect(m_status, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            setState(QStringLiteral("failed"), tr("Could not run Claude Code."));
        }
    });
    m_status->start(claude, {QStringLiteral("auth"), QStringLiteral("status"), QStringLiteral("--json")});
    limit->start(20000);
}

void ClaudeSetup::install()
{
    killAndForget(m_fetch);
    m_fetchLog.clear();
    setState(QStringLiteral("installing"));
    setStage(QStringLiteral("checking"));
    m_fetch = new QProcess(this);
    m_fetch->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_fetch, &QProcess::readyRead, this, &ClaudeSetup::readInstallerOutput);
    connect(m_fetch, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            setStage(QString());
            setState(QStringLiteral("failed"), tr("Could not start the Claude Code installer."));
        }
    });
    connect(m_fetch, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        readInstallerOutput();
        setStage(QString());
        if (code == 0) {
            refresh();
        } else if (code == 75) {
            setState(QStringLiteral("no-network"), tr("There is no network connection yet. Connect, then try again."));
        } else if (code == 73) {
            // nisse-fetch-claude checked the room before downloading and said what it needs in its last line (N-515d)
            const QStringList lines = m_fetchLog.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            const QString said = lines.isEmpty() ? QString() : lines.last().trimmed();
            setState(QStringLiteral("no-room"), said.isEmpty() ? tr("There is not enough free space to install Claude Code.") : said);
        } else {
            const QStringList lines = m_fetchLog.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            setState(QStringLiteral("failed"), tr("The installer did not finish."), lines.mid(qMax(0, lines.size() - 6)).join(QLatin1Char('\n')));
        }
    });
    m_fetch->start(fetchProgram(), {});
}

void ClaudeSetup::readInstallerOutput()
{
    if (!m_fetch) {
        return;
    }
    const QString text = QString::fromUtf8(m_fetch->readAll());
    m_fetchLog += text;
    // the real installer's stage lines, measured in the build VM (docs/claude-code-setup.md); there is no progress number to read
    if (text.contains(QLatin1String("Setting up launcher"))) {
        setStage(QStringLiteral("finishing"));
    } else if (text.contains(QLatin1String("Installing Claude Code"))) {
        setStage(QStringLiteral("downloading"));
    }
}

void ClaudeSetup::startSignIn()
{
    const QString claude = findClaude();
    if (claude.isEmpty()) {
        setState(QStringLiteral("missing"));
        return;
    }
    killAndForget(m_login);
    m_loginLog.clear();
    m_invalidSeen = 0;
    m_cancelled = false;
    if (!m_url.isEmpty()) {
        m_url.clear();
        Q_EMIT signInUrlChanged();
    }
    setState(QStringLiteral("checking"));
    m_login = new QProcess(this);
    m_login->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_login, &QProcess::readyRead, this, &ClaudeSetup::readLoginOutput);
    connect(m_login, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            setState(QStringLiteral("failed"), tr("Could not start the sign-in."));
        }
    });
    connect(m_login, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        readLoginOutput();
        const QStringList lines = m_loginLog.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        const QString lastWords = lines.mid(qMax(0, lines.size() - 4)).join(QLatin1Char('\n'));
        if (m_cancelled) {
            refresh();
        } else if (m_url.isEmpty()) {
            setState(QStringLiteral("failed"), tr("The sign-in could not start."), lastWords);
        } else if (m_loginLog.contains(QLatin1String("wasn't accepted")) || m_loginLog.contains(QLatin1String("Couldn't log in"))) {
            // N-515f: the CLI ends the login when the service refuses a whole code; a new code needs a new sign-in
            m_url.clear();
            Q_EMIT signInUrlChanged();
            setState(QStringLiteral("signed-out"), tr("That code was not accepted. Press Sign In to get a new code."));
        } else if (status != QProcess::NormalExit || code != 0) {
            // any other end is said, with the CLI's own last words, so a change of its wording is never silent (N-515f)
            m_url.clear();
            Q_EMIT signInUrlChanged();
            setState(QStringLiteral("failed"), tr("The sign-in did not finish."), lastWords);
        } else {
            refresh();
        }
    });
    // the CLI opens the browser itself; the window shows the link as a fallback and does not open a second tab
    m_login->start(claude, {QStringLiteral("auth"), QStringLiteral("login")});
}

void ClaudeSetup::readLoginOutput()
{
    if (!m_login || m_cancelled) {
        return;
    }
    m_loginLog += QString::fromUtf8(m_login->readAll());
    if (m_url.isEmpty()) {
        const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("https?://\\S+")).match(m_loginLog);
        if (m.hasMatch()) {
            m_url = m.captured(0);
            Q_EMIT signInUrlChanged();
            setState(QStringLiteral("signing-in"));
        }
    }
    // the CLI's two wordings for a code it will not try (N-515f): the earlier one, and the current one for a code without its # part
    const int invalid = m_loginLog.count(QLatin1String("Invalid code")) + m_loginLog.count(QLatin1String("doesn't look like the full code"));
    if (invalid > m_invalidSeen) {
        m_invalidSeen = invalid;
        setState(QStringLiteral("wrong-code"), tr("That code did not work. Copy the whole code from the sign-in page and paste it again."));
    }
}

void ClaudeSetup::submitCode(const QString &code)
{
    const QString trimmed = code.trimmed();
    if (trimmed.isEmpty() || !m_login || m_login->state() != QProcess::Running) {
        return;
    }
    setState(QStringLiteral("signing-in"));
    m_login->write(trimmed.toUtf8() + '\n');
}

void ClaudeSetup::cancelSignIn()
{
    if (m_login && m_login->state() == QProcess::Running) {
        m_cancelled = true;
        m_login->kill();
    } else {
        refresh();
    }
    if (!m_url.isEmpty()) {
        m_url.clear();
        Q_EMIT signInUrlChanged();
    }
}

void ClaudeSetup::signOut()
{
    const QString claude = findClaude();
    if (claude.isEmpty()) {
        refresh();
        return;
    }
    killAndForget(m_logout);
    m_logout = new QProcess(this);
    connect(m_logout, &QProcess::finished, this, [this] { refresh(); });
    connect(m_logout, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            refresh();
        }
    });
    m_logout->start(claude, {QStringLiteral("auth"), QStringLiteral("logout")});
}
