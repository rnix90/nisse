// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <functional>

// The saved passwords (N-621), asked of the screen service over its own socket: the value goes from here to that
// service and nowhere else, never across the session bus.
class PasswordStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList names READ names NOTIFY namesChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit PasswordStore(const QString &socket = QStringLiteral("/run/nisse-screen/sock"), QObject *parent = nullptr);

    QStringList names() const { return m_names; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void save(const QString &name, const QString &value);
    Q_INVOKABLE void remove(const QString &name);

signals:
    void namesChanged();
    void errorChanged();
    void saved();

private:
    // One request on its own connection; `done` gets the result, a refusal or no answer sets the error.
    void ask(const QJsonObject &request, std::function<void(const QJsonObject &)> done);
    void setError(const QString &error);

    QString m_socket;
    QStringList m_names;
    QString m_error;
};
