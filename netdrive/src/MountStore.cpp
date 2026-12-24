// SPDX-License-Identifier: GPL-2.0-or-later
#include "MountStore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTimer>

static constexpr int LIST_MS = 15000;

MountStore::MountStore(const QString &program, QObject *parent) : QObject(parent), m_program(program) {}

MountStore::~MountStore() = default;

QStringList MountStore::freeLetters() const
{
    QStringList used;
    for (const QVariant &d : m_drives)
        used << d.toMap().value(QStringLiteral("letter")).toString();
    QStringList out;
    for (char c = 'Z'; c >= 'D'; --c) {
        const QString letter = QString(QChar::fromLatin1(c));
        if (!used.contains(letter))
            out << letter;
    }
    return out;
}

QVariantMap MountStore::parseFolder(const QString &input)
{
    const QString text = input.trimmed();
    static const QRegularExpression unc(QStringLiteral(R"(^(?:\\\\|//|smb://)([^\\/:\s]+)[\\/]+([^\\/].*?)[\\/]*$)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression nfs(QStringLiteral(R"(^(?:nfs://)?([^\\/:\s]+):?(/[^/].*?)/*$)"), QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch m = unc.match(text);
    if (m.hasMatch()) {
        QString share = m.captured(2);
        share.replace(QLatin1Char('\\'), QLatin1Char('/'));
        return {{QStringLiteral("kind"), QStringLiteral("smb")}, {QStringLiteral("server"), m.captured(1)}, {QStringLiteral("share"), share}};
    }
    if (!text.contains(QLatin1Char('\\'))) {
        m = nfs.match(text);
        if (m.hasMatch())
            return {{QStringLiteral("kind"), QStringLiteral("nfs")}, {QStringLiteral("server"), m.captured(1)}, {QStringLiteral("share"), m.captured(2)}};
    }
    return {};
}

void MountStore::refresh()
{
    if (m_listing)
        return;
    auto *process = new QProcess(this);
    m_listing = process;
    auto *patience = new QTimer(process);
    patience->setSingleShot(true);
    connect(patience, &QTimer::timeout, process, &QProcess::kill);
    auto done = [this, process](const QByteArray &out, bool ran) {
        const QJsonDocument doc = QJsonDocument::fromJson(out);
        const bool usable = ran && doc.isArray();
        m_failed = !usable;
        m_drives = usable ? doc.array().toVariantList() : QVariantList();
        emit changed();
        process->deleteLater();
    };
    connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
        done(process->readAllStandardOutput(), status == QProcess::NormalExit && code == 0);
    });
    connect(process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done({}, false);
    });
    patience->start(LIST_MS);
    process->start(m_program, {QStringLiteral("list")});
}

void MountStore::setError(const QString &error)
{
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}

void MountStore::run(const QStringList &args, const QByteArray &input, const QString &failureText)
{
    m_busy = true;
    emit busyChanged();
    setError({});
    auto *process = new QProcess(this);
    auto finish = [this, process](const QString &error) {
        setError(error);
        m_busy = false;
        emit busyChanged();
        process->deleteLater();
        if (error.isEmpty())
            emit done();
        refresh();
    };
    connect(process, &QProcess::finished, this, [process, finish, failureText](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && code == 0) {
            finish({});
            return;
        }
        // the program says why on a line of its own, "nisse-mounts: ..."; pkexec's 126 and 127 (the box was dismissed, or the password refused) say nothing
        QString why;
        const QByteArray prefix = "nisse-mounts: ";
        for (const QByteArray &line : process->readAllStandardError().split('\n')) {
            if (line.startsWith(prefix))
                why = QString::fromUtf8(line.mid(prefix.size())).trimmed();
        }
        finish(why.isEmpty() ? failureText : why);
    });
    connect(process, &QProcess::errorOccurred, this, [finish, failureText](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(failureText);
    });
    connect(process, &QProcess::started, process, [process, input]() {
        if (!input.isEmpty())
            process->write(input);
        process->closeWriteChannel();
    });
    process->start(m_program, args);
}

void MountStore::map(const QString &letter, const QString &folder, const QString &username, const QString &password, bool readOnly)
{
    if (m_busy)
        return;
    const QVariantMap where = parseFolder(folder);
    if (where.isEmpty()) {
        setError(tr("Type the folder as \\\\server\\share, or server:/export for an NFS share."));
        return;
    }
    const bool smb = where.value(QStringLiteral("kind")).toString() == QLatin1String("smb");
    if (!username.isEmpty() && (!smb || password.isEmpty())) {
        setError(smb ? tr("A login needs a password too.") : tr("A login only works for a Windows share."));
        return;
    }
    QStringList args = {QStringLiteral("add"), QStringLiteral("--kind"), where.value(QStringLiteral("kind")).toString(), QStringLiteral("--server"),
                        where.value(QStringLiteral("server")).toString(), QStringLiteral("--share"), where.value(QStringLiteral("share")).toString()};
    if (!letter.isEmpty())
        args << QStringLiteral("--letter") << letter;
    if (readOnly)
        args << QStringLiteral("--read-only");
    QByteArray input;
    if (!username.isEmpty()) {
        args << QStringLiteral("--username") << username << QStringLiteral("--password-stdin");
        input = password.toUtf8() + '\n';
    }
    run(args, input, tr("The drive was not mapped."));
}

void MountStore::disconnectDrive(const QString &name)
{
    if (m_busy || name.isEmpty())
        return;
    run({QStringLiteral("remove"), name}, {}, tr("The drive was not disconnected."));
}
