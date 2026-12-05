// SPDX-License-Identifier: GPL-2.0-or-later
#include "PasswordStore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QTimer>

// The service does one thing at a time, so an answer can wait behind what the AI is doing.
static constexpr int ANSWER_MS = 30000;

PasswordStore::PasswordStore(const QString &socket, QObject *parent) : QObject(parent), m_socket(socket) {}

void PasswordStore::setError(const QString &error)
{
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}

void PasswordStore::ask(const QJsonObject &request, std::function<void(const QJsonObject &)> done)
{
    auto *socket = new QLocalSocket(this);
    auto *patience = new QTimer(socket);
    patience->setSingleShot(true);
    // Whichever comes first ends it, once.
    auto finish = [this, socket, patience, done](const QByteArray &line) {
        if (socket->property("finished").toBool())
            return;
        socket->setProperty("finished", true);
        patience->stop();
        const QJsonObject reply = QJsonDocument::fromJson(line).object();
        if (reply.value(QStringLiteral("ok")).toBool()) {
            done(reply.value(QStringLiteral("result")).toObject());
        } else {
            const QString message =
                reply.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
            setError(message.isEmpty() ? tr("The screen service did not answer.") : message);
        }
        socket->deleteLater();
    };
    const QByteArray line = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    connect(socket, &QLocalSocket::connected, socket, [socket, line] { socket->write(line); });
    connect(socket, &QLocalSocket::readyRead, socket, [socket, finish] {
        if (socket->canReadLine())
            finish(socket->readLine());
    });
    connect(socket, &QLocalSocket::errorOccurred, socket, [finish] { finish({}); });
    connect(patience, &QTimer::timeout, socket, [finish] { finish({}); });
    patience->start(ANSWER_MS);
    socket->connectToServer(m_socket);
}

void PasswordStore::refresh()
{
    ask({{"id", 1}, {"op", "password_list"}}, [this](const QJsonObject &result) {
        QStringList names;
        for (const QJsonValue &name : result.value(QStringLiteral("names")).toArray())
            names << name.toString();
        if (names != m_names) {
            m_names = names;
            emit namesChanged();
        }
    });
}

void PasswordStore::save(const QString &name, const QString &value)
{
    setError({});
    ask({{"id", 1}, {"op", "password_set"}, {"name", name}, {"value", value}}, [this](const QJsonObject &) {
        emit saved();
        refresh();
    });
}

void PasswordStore::remove(const QString &name)
{
    setError({});
    ask({{"id", 1}, {"op", "password_remove"}, {"name", name}}, [this](const QJsonObject &) { refresh(); });
}
