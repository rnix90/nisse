// SPDX-License-Identifier: GPL-2.0-or-later
#include "AiSetup.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace
{
// What Claude Code is, to this card. Another provider is another one of these (N-921).
struct Provider {
    QString name;
    QString envProgram;   // test override for the program
    QString homeProgram;  // where nisse-fetch-claude puts it, under the home folder
    QString programName;  // the name on PATH
    QStringList authArgs; // asks whether it is signed in
    QString opener;       // the setup window
    QString openerEnv;    // test override for the window's program
    QStringList openerArgs;
    QString subscriptionBackend; // the backend label for which signing in matters
};

const Provider &claudeCode()
{
    static const Provider p{QStringLiteral("Claude Code"),
                            QStringLiteral("NISSE_CLAUDE"),
                            QStringLiteral("/.local/bin/claude"),
                            QStringLiteral("claude"),
                            {QStringLiteral("auth"), QStringLiteral("status"), QStringLiteral("--json")},
                            QStringLiteral("nisse-welcome"),
                            QStringLiteral("NISSE_WELCOME"),
                            {QStringLiteral("--claude")},
                            QStringLiteral("max")};
    return p;
}

// The pick made at setup (N-921g): claude, openai, google, xai, api or local; anything else counts as claude.
struct Pick {
    QString name;    // the vendor's name, as the person reads it
    QString cli;     // the program, and what its sign-in mark is called
    QString backend; // the backend label the setup's template gives it
};

QString firstLine(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readLine(64)).trimmed() : QString();
}

// The person's own pick (the AI picker writes ~/.config/nisse/provider), else what setup recorded for the whole system.
QString chosenProvider()
{
    static const QStringList picks = {QStringLiteral("openai"), QStringLiteral("google"), QStringLiteral("xai"), QStringLiteral("api"), QStringLiteral("local")};
    const QByteArray xdg = qgetenv("XDG_CONFIG_HOME");
    const QString mine = firstLine((xdg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config") : QString::fromLocal8Bit(xdg)) + QStringLiteral("/nisse/provider"));
    if (picks.contains(mine))
        return mine;
    const QByteArray forced = qgetenv("NISSE_PROVIDER_FILE");
    const QString v = firstLine(forced.isEmpty() ? QStringLiteral("/var/lib/nisse/provider") : QString::fromLocal8Bit(forced));
    return picks.contains(v) ? v : QStringLiteral("claude");
}

// The picks that have a program of their own to install and sign in. api and local have none; claude is the table above.
bool cloudPick(const QString &pick, Pick *out)
{
    if (pick == QLatin1String("openai"))
        *out = {QStringLiteral("OpenAI"), QStringLiteral("codex"), QStringLiteral("openai")};
    else if (pick == QLatin1String("google"))
        *out = {QStringLiteral("Google"), QStringLiteral("agy"), QStringLiteral("google")};
    else if (pick == QLatin1String("xai"))
        *out = {QStringLiteral("xAI Grok Build"), QStringLiteral("grok"), QStringLiteral("xai")};
    else
        return false;
    return true;
}

QString findPickProgram(const Pick &p)
{
    const QByteArray forced = qgetenv("NISSE_PROVIDER_BIN");
    if (!forced.isEmpty())
        return QFileInfo(QString::fromLocal8Bit(forced)).isExecutable() ? QString::fromLocal8Bit(forced) : QString();
    for (const QString &d : {QDir::homePath() + QStringLiteral("/.local/bin"), QDir::homePath() + QStringLiteral("/.grok/bin")})
        if (QFileInfo(d + QLatin1Char('/') + p.cli).isExecutable())
            return d + QLatin1Char('/') + p.cli;
    return QStandardPaths::findExecutable(p.cli);
}

// nisse's setup window leaves this mark when a sign-in in its terminal ended well (ProviderSetup in nisse-welcome)
bool signedInMark(const Pick &p)
{
    const QByteArray state = qgetenv("XDG_STATE_HOME");
    const QString base = state.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/state") : QString::fromLocal8Bit(state);
    return QFile::exists(base + QStringLiteral("/nisse/") + p.cli + QStringLiteral("-signed-in"));
}

// nisse's setup window leaves this mark when the key of Other API Key went to the wallet (ProviderSetup::saveKey in nisse-welcome)
bool apiKeySaved()
{
    const QByteArray state = qgetenv("XDG_STATE_HOME");
    const QString base = state.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/state") : QString::fromLocal8Bit(state);
    return QFile::exists(base + QStringLiteral("/nisse/api-key-saved"));
}

QString findProgram(const Provider &p)
{
    const QByteArray forced = qgetenv(p.envProgram.toLatin1().constData());
    if (!forced.isEmpty())
        return QFileInfo(QString::fromLocal8Bit(forced)).isExecutable() ? QString::fromLocal8Bit(forced) : QString();
    const QString mine = QDir::homePath() + p.homeProgram;
    if (QFileInfo(mine).isExecutable())
        return mine;
    return QStandardPaths::findExecutable(p.programName);
}
}

AiSetup::AiSetup(QObject *parent)
    : QObject(parent)
{
    m_recheck.setSingleShot(true);
    connect(&m_recheck, &QTimer::timeout, this, &AiSetup::refresh);
    m_openerWatch.setInterval(500);
    connect(&m_openerWatch, &QTimer::timeout, this, &AiSetup::watchOpener);
}

bool AiSetup::cardVisible() const
{
    if (m_state == QLatin1String("missing"))
        return true;
    Pick pick;
    if (chosenProvider() == QLatin1String("api"))
        return m_state == QLatin1String("needs-key");
    if (cloudPick(chosenProvider(), &pick))
        return m_state == QLatin1String("signed-out") && m_backend == pick.backend;
    // signing in matters only when the work goes through the person's Claude account; a local model needs the program but no account, and
    // while the backend is not known yet there is nothing to say
    return m_state == QLatin1String("signed-out") && m_backend == claudeCode().subscriptionBackend;
}

QString AiSetup::headline() const
{
    if (chosenProvider() == QLatin1String("api"))
        return tr("Add Your Key");
    Pick pick;
    if (cloudPick(chosenProvider(), &pick))
        return m_state == QLatin1String("signed-out") ? tr("Sign In to %1").arg(pick.name) : tr("Set Up Your AI");
    if (m_state == QLatin1String("signed-out"))
        return tr("Sign In to %1").arg(claudeCode().name);
    return tr("Set Up %1").arg(claudeCode().name);
}

QString AiSetup::sentence() const
{
    if (chosenProvider() == QLatin1String("api"))
        return tr("Add your key to start chatting.");
    Pick pick;
    if (cloudPick(chosenProvider(), &pick)) {
        if (m_state == QLatin1String("signed-out"))
            return tr("Sign in to start chatting.");
        return !m_installSentence.isEmpty() ? m_installSentence : tr("%1 is not installed yet. Set it up to start chatting.").arg(pick.name);
    }
    if (m_state == QLatin1String("signed-out"))
        return tr("Sign in with your Claude account to start chatting.");
    if (!m_installSentence.isEmpty())
        return m_installSentence;
    return tr("%1 is not installed yet. Set it up to start chatting.").arg(claudeCode().name);
}

QString AiSetup::button() const
{
    if (chosenProvider() == QLatin1String("api"))
        return tr("Add Your Key");
    Pick pick;
    if (cloudPick(chosenProvider(), &pick))
        return m_state == QLatin1String("signed-out") ? tr("Sign In") : tr("Set Up Your AI");
    if (m_state == QLatin1String("signed-out"))
        return tr("Sign In");
    return tr("Set Up %1").arg(claudeCode().name);
}

void AiSetup::setBackend(const QString &label)
{
    if (label == m_backend)
        return;
    m_backend = label;
    emit changed();
}

void AiSetup::setInstallSentence(const QString &sentence)
{
    if (sentence == m_installSentence)
        return;
    m_installSentence = sentence;
    emit changed();
}

void AiSetup::setState(const QString &state)
{
    const bool was = cardVisible();
    m_state = state;
    emit changed();
    // look again now and then while the card is up, so it goes away by itself once the person has signed in
    if (cardVisible())
        m_recheck.start(m_recheckMs);
    else
        m_recheck.stop();
    Q_UNUSED(was)
}

void AiSetup::refresh()
{
    if (m_status) {
        m_status->disconnect(this);
        m_status->kill();
        m_status->deleteLater();
        m_status = nullptr;
    }
    // the local model and Other API Key have no program to install or sign in here; the other picks are checked by their program and the sign-in mark
    const QString pickName = chosenProvider();
    if (pickName == QLatin1String("local")) {
        setState(QStringLiteral("ready"));
        return;
    }
    // Other API Key has no program, only a key in the wallet that the setup window saves
    if (pickName == QLatin1String("api")) {
        setState(apiKeySaved() ? QStringLiteral("ready") : QStringLiteral("needs-key"));
        return;
    }
    Pick pick;
    if (cloudPick(pickName, &pick)) {
        if (findPickProgram(pick).isEmpty())
            setState(QStringLiteral("missing"));
        else
            setState(signedInMark(pick) ? QStringLiteral("ready") : QStringLiteral("signed-out"));
        return;
    }
    const QString program = findProgram(claudeCode());
    if (program.isEmpty()) {
        setState(QStringLiteral("missing"));
        return;
    }
    m_status = new QProcess(this);
    auto *limit = new QTimer(m_status);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, m_status, [p = m_status] { p->kill(); });
    connect(m_status, &QProcess::finished, this, [this] {
        const QByteArray out = m_status->readAllStandardOutput();
        m_status->deleteLater();
        m_status = nullptr;
        applyAuth(out);
    });
    connect(m_status, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_status) {
            m_status->deleteLater();
            m_status = nullptr;
            applyAuth(QByteArray()); // cannot tell: say nothing
        }
    });
    m_status->start(program, claudeCode().authArgs);
    limit->start(20000);
}

void AiSetup::applyAuth(const QByteArray &output)
{
    const QJsonObject o = QJsonDocument::fromJson(output).object();
    // a status that cannot be read is not a reason to nag: the setup window can say more, and the banner covers a failed install
    if (!o.contains(QStringLiteral("loggedIn")) || o.value(QStringLiteral("loggedIn")).toBool())
        setState(QStringLiteral("ready"));
    else
        setState(QStringLiteral("signed-out"));
}

void AiSetup::open()
{
    if (m_openerPid != 0)
        return; // the window is already open
    const Provider &p = claudeCode();
    const QByteArray forced = qgetenv(p.openerEnv.toLatin1().constData());
    const QString program = forced.isEmpty() ? p.opener : QString::fromLocal8Bit(forced);
    // detached: the setup window outlives the panel, and its end is noticed by the process going away
    if (QProcess::startDetached(program, p.openerArgs, QString(), &m_openerPid))
        m_openerWatch.start();
    else
        m_openerPid = 0;
}

void AiSetup::watchOpener()
{
    if (m_openerPid != 0 && QFileInfo::exists(QStringLiteral("/proc/%1").arg(m_openerPid)))
        return;
    m_openerWatch.stop();
    m_openerPid = 0;
    refresh(); // the person has closed the window: whatever they did there shows now
}
