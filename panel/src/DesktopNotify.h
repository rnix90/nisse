// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <functional>

// Sends one desktop notification through org.freedesktop.Notifications (Plasma shows it) with a default action, says
// when that notification was clicked, and closes it again when asked (N-205a). No KDE library needed.
class DesktopNotify : public QObject
{
    Q_OBJECT
public:
    explicit DesktopNotify(QObject *parent = nullptr);
    // Shows a notice; returns our key for it, which `close` takes. `choices` are extra buttons, pairs of an action name and
    // a label ("install", "Install"); `urgent` (an approval) asks for the "needs you" sound, a plain notice does not.
    int show(const QString &title, const QString &body, const QStringList &choices = {}, bool urgent = true);
    // Closes notice KEY: at once when the server has said which id it got, else as soon as it does. Once only.
    void close(int key);
    // The server said notice KEY got id ID (public so a test can play the server's part).
    void shown(int key, uint id);
    // How a call goes out (the session bus; a test records them instead).
    void setSender(std::function<void(const QDBusMessage &)> send) { m_send = std::move(send); }
    // The Notify call for one notice, built without a bus so a test can read it.
    static QDBusMessage message(const QString &title, const QString &body, const QStringList &choices = {},
                                bool urgent = true);
    // The CloseNotification call for the server's id ID.
    static QDBusMessage closeMessage(uint id);
    // The sound the notice asks for: the nisse sound theme (the nisse-sounds package) answers to this name.
    static QString soundName();

signals:
    // The person clicked one of our notifications.
    void activated();
    // The person picked one of a notice's choices (its action name), on notice KEY.
    void actionChosen(int key, const QString &action);
    // The xdg-activation token of a click on one of our notices (sent just before the click itself): it lets the window that the
    // click opens take the keyboard.
    void activationTokenProvided(const QString &token);

private slots:
    void onActionInvoked(uint id, const QString &action);
    void onActivationToken(uint id, const QString &token);

private:
    QSet<uint> m_ours;
    QHash<int, uint> m_ids;     // our key -> the server's id, while the notice may still be closed
    QHash<uint, int> m_keys;    // the server's id -> our key, to say which notice a choice was made on
    QSet<int> m_closeWhenKnown; // closes asked for before the server answered
    QSet<int> m_closed;
    int m_next = 0;
    std::function<void(const QDBusMessage &)> m_send;
};
