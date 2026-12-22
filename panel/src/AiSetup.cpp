// SPDX-License-Identifier: GPL-2.0-or-later
#include "AiSetup.h"

#include <QCoreApplication>
#include <QDir>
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
    // signing in matters only when the work goes through the person's Claude account; a local model needs the program but no account, and
    // while the backend is not known yet there is nothing to say
    return m_state == QLatin1String("signed-out") && m_backend == claudeCode().subscriptionBackend;
}

QString AiSetup::headline() const
{
    if (m_state == QLatin1String("signed-out"))
        return tr("Sign In to %1").arg(claudeCode().name);
    return tr("Set Up %1").arg(claudeCode().name);
}

QString AiSetup::sentence() const
{
    if (m_state == QLatin1String("signed-out"))
        return tr("Sign in with your Claude account to start chatting.");
    if (!m_installSentence.isEmpty())
        return m_installSentence;
    return tr("%1 is not installed yet. Set it up to start chatting.").arg(claudeCode().name);
}

QString AiSetup::button() const
{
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
