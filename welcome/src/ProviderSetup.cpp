// SPDX-License-Identifier: GPL-2.0-or-later
#include "ProviderSetup.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace
{
const QStringList kPicks = {QStringLiteral("claude"), QStringLiteral("openai"), QStringLiteral("google"), QStringLiteral("xai"), QStringLiteral("api"), QStringLiteral("local")};
}

namespace
{
QString configDir()
{
    const QByteArray xdg = qgetenv("XDG_CONFIG_HOME");
    return (xdg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config") : QString::fromLocal8Bit(xdg)) + QStringLiteral("/nisse");
}

QString firstLine(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readLine(64)).trimmed() : QString();
}
}

QString ProviderSetup::chosen()
{
    const QString mine = firstLine(configDir() + QStringLiteral("/provider"));
    if (kPicks.contains(mine)) {
        return mine;
    }
    const QByteArray forced = qgetenv("NISSE_PROVIDER_FILE");
    const QString v = firstLine(forced.isEmpty() ? QStringLiteral("/var/lib/nisse/provider") : QString::fromLocal8Bit(forced));
    return kPicks.contains(v) ? v : QStringLiteral("claude");
}

QString ProviderSetup::choose(const QString &pick)
{
    if (!kPicks.contains(pick)) {
        return tr("That is not one of the choices.");
    }
    const QByteArray forced = qgetenv("NISSE_PROVIDER_TEMPLATES");
    QFile templ((forced.isEmpty() ? QStringLiteral("/usr/share/nisse/providers") : QString::fromLocal8Bit(forced)) + QLatin1Char('/') + pick + QStringLiteral(".toml"));
    if (!templ.open(QIODevice::ReadOnly)) {
        return tr("nisse has no settings for that choice on this computer.");
    }
    const QByteArray body = templ.readAll();
    const QString target = configDir() + QStringLiteral("/backends.toml");
    // a file the person wrote is theirs: only a file made from one of nisse's templates is replaced
    QFile existing(target);
    if (existing.exists() && existing.open(QIODevice::ReadOnly) && !existing.readAll().contains("nisse-provider-template")) {
        return tr("You have your own backends file, so change the AI in Settings instead.");
    }
    existing.close();
    QDir().mkpath(configDir());
    QFile out(target);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(body) != body.size()) {
        return tr("Could not save that choice.");
    }
    out.close();
    QFile mark(configDir() + QStringLiteral("/provider"));
    if (!mark.open(QIODevice::WriteOnly | QIODevice::Truncate) || mark.write((pick + QLatin1Char('\n')).toUtf8()) < 0) {
        return tr("Could not save that choice.");
    }
    mark.close();
    m_provider = pick;
    Q_EMIT providerChanged();
    refresh();
    return QString();
}

ProviderSetup::ProviderSetup(QObject *parent)
    : QObject(parent)
    , m_provider(chosen())
    , m_state(QStringLiteral("checking"))
{
}

ProviderSetup::~ProviderSetup()
{
    killAndForget(m_fetch);
    killAndForget(m_terminal);
}

QString ProviderSetup::title() const
{
    if (m_provider == QLatin1String("openai")) {
        return tr("OpenAI");
    }
    if (m_provider == QLatin1String("google")) {
        return tr("Google");
    }
    if (m_provider == QLatin1String("xai")) {
        return tr("xAI Grok Build");
    }
    if (m_provider == QLatin1String("api")) {
        return tr("Other API Key");
    }
    if (m_provider == QLatin1String("local")) {
        return tr("Local Model");
    }
    return tr("Claude");
}

QString ProviderSetup::cliName() const
{
    if (m_provider == QLatin1String("openai")) {
        return QStringLiteral("codex");
    }
    if (m_provider == QLatin1String("xai")) {
        return QStringLiteral("grok");
    }
    if (m_provider == QLatin1String("google")) {
        return QStringLiteral("agy");
    }
    return QString();
}

QString ProviderSetup::program() const
{
    const QByteArray forced = qgetenv("NISSE_PROVIDER_BIN");
    if (!forced.isEmpty()) {
        return QFileInfo(QString::fromLocal8Bit(forced)).isExecutable() ? QString::fromLocal8Bit(forced) : QString();
    }
    const QString name = cliName();
    if (name.isEmpty()) {
        return QString();
    }
    // where each vendor's own installer puts it, then the PATH
    for (const QString &dir : {QDir::homePath() + QStringLiteral("/.local/bin"), QDir::homePath() + QStringLiteral("/.grok/bin")}) {
        if (QFileInfo(dir + QLatin1Char('/') + name).isExecutable()) {
            return dir + QLatin1Char('/') + name;
        }
    }
    return QStandardPaths::findExecutable(name);
}

QString ProviderSetup::markerPath() const
{
    const QByteArray state = qgetenv("XDG_STATE_HOME");
    const QString base = state.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/state") : QString::fromLocal8Bit(state);
    return base + QStringLiteral("/nisse/") + cliName() + QStringLiteral("-signed-in");
}

int ProviderSetup::step() const
{
    if (m_state == QLatin1String("signed-in")) {
        return 3;
    }
    if (m_state == QLatin1String("signed-out") || m_state == QLatin1String("signing-in")) {
        return 2;
    }
    if (m_state == QLatin1String("failed")) {
        return program().isEmpty() ? 1 : 2;
    }
    return 1;
}

bool ProviderSetup::busy() const
{
    return m_state == QLatin1String("checking") || m_state == QLatin1String("installing");
}

void ProviderSetup::setState(const QString &state, const QString &message, const QString &detail)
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

void ProviderSetup::setStage(const QString &stage)
{
    if (stage != m_stage) {
        m_stage = stage;
        Q_EMIT stageChanged();
    }
}

void ProviderSetup::killAndForget(QProcess *&p)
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

void ProviderSetup::refresh()
{
    if (m_provider == QLatin1String("api")) {
        setState(QStringLiteral("elsewhere"), tr("Add the company's address, a model name and your key in Settings, under Backends. The local model answers until you do."));
        return;
    }
    if (m_provider == QLatin1String("local") || m_provider == QLatin1String("claude")) {
        setState(QStringLiteral("elsewhere"), tr("Nothing more to set up here. The local model runs on this computer."));
        return;
    }
    if (program().isEmpty()) {
        if (m_provider == QLatin1String("google")) {
            setState(QStringLiteral("manual"), tr("nisse cannot install Google's Antigravity yet. Install it yourself, then open this window again. The local model answers until then."));
        } else {
            setState(QStringLiteral("missing"));
        }
        return;
    }
    setState(QFile::exists(markerPath()) ? QStringLiteral("signed-in") : QStringLiteral("signed-out"));
}

void ProviderSetup::install()
{
    if (cliName().isEmpty() || m_provider == QLatin1String("google")) {
        return;
    }
    killAndForget(m_fetch);
    m_fetchLog.clear();
    setState(QStringLiteral("installing"));
    setStage(QStringLiteral("downloading"));
    m_fetch = new QProcess(this);
    m_fetch->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_fetch, &QProcess::readyRead, this, [this] { m_fetchLog += QString::fromUtf8(m_fetch->readAll()); });
    connect(m_fetch, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            setStage(QString());
            setState(QStringLiteral("failed"), tr("Could not start the installer."));
        }
    });
    connect(m_fetch, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        m_fetchLog += QString::fromUtf8(m_fetch->readAll());
        setStage(QString());
        const QStringList lines = m_fetchLog.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (code == 0) {
            refresh();
        } else if (code == 75) {
            setState(QStringLiteral("no-network"), tr("There is no network connection yet. Connect, then try again."));
        } else if (code == 73) {
            const QString said = lines.isEmpty() ? QString() : lines.last().trimmed();
            setState(QStringLiteral("no-room"), said.isEmpty() ? tr("There is not enough free space to install it.") : said);
        } else {
            setState(QStringLiteral("failed"), tr("The installer did not finish."), lines.mid(qMax(0, lines.size() - 6)).join(QLatin1Char('\n')));
        }
    });
    const QByteArray forced = qgetenv("NISSE_FETCH_PROVIDER");
    m_fetch->start(forced.isEmpty() ? QStringLiteral("nisse-fetch-provider") : QString::fromLocal8Bit(forced), {cliName()});
}

void ProviderSetup::startSignIn()
{
    const QString bin = program();
    if (bin.isEmpty() || m_provider == QLatin1String("api") || m_provider == QLatin1String("local") || m_provider == QLatin1String("claude")) {
        return;
    }
    killAndForget(m_terminal);
    m_cancelled = false;
    setState(QStringLiteral("signing-in"));
    m_terminal = new QProcess(this);
    // the vendors' own sign-in: Codex and Grok print a code and an address to open on any device; Antigravity signs in inside its own screen
    QStringList args = {QStringLiteral("-e"), bin};
    if (m_provider != QLatin1String("google")) {
        args << QStringLiteral("login") << QStringLiteral("--device-auth");
    }
    connect(m_terminal, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            setState(QStringLiteral("signed-out"), tr("Could not open a terminal window for the sign-in."));
        }
    });
    connect(m_terminal, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (m_cancelled) {
            return;
        }
        if (code == 0 && status == QProcess::NormalExit) {
            const QString marker = markerPath();
            QDir().mkpath(QFileInfo(marker).absolutePath());
            QFile f(marker);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                f.write("signed in\n");
            }
            setState(QStringLiteral("signed-in"));
        } else {
            setState(QStringLiteral("signed-out"), tr("The sign-in did not finish. Press Sign In to try again."));
        }
    });
    const QByteArray forced = qgetenv("NISSE_TERMINAL");
    m_terminal->start(forced.isEmpty() ? QStringLiteral("konsole") : QString::fromLocal8Bit(forced), args);
}

void ProviderSetup::cancelSignIn()
{
    m_cancelled = true;
    killAndForget(m_terminal);
    refresh();
}
