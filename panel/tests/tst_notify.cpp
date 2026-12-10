// SPDX-License-Identifier: GPL-2.0-or-later
// The desktop notice for an approval (N-205) asks for the nisse "needs you" sound (N-414): the sound theme the nisse-sounds
// package installs answers to that name, and Plasma's notification server plays the sound-name hint of a notice.
#include "DesktopNotify.h"

#include <QDBusMessage>
#include <QSignalSpy>
#include <QtTest>

namespace {
QVariantMap hints(const QDBusMessage &m)
{
    return m.arguments().at(6).toMap();
}
}

class NotifyTest : public QObject
{
    Q_OBJECT
private slots:
    void theNoticeIsAFreedesktopNotifyCallFromTheNissePanel()
    {
        const QDBusMessage m = DesktopNotify::message(QStringLiteral("nisse needs you"), QStringLiteral("git push origin main"));
        QCOMPARE(m.type(), QDBusMessage::MethodCallMessage);
        QCOMPARE(m.service(), QStringLiteral("org.freedesktop.Notifications"));
        QCOMPARE(m.interface(), QStringLiteral("org.freedesktop.Notifications"));
        QCOMPARE(m.member(), QStringLiteral("Notify"));
        QCOMPARE(m.arguments().size(), 8); // app, replaces id, icon, summary, body, actions, hints, timeout
        QCOMPARE(m.arguments().at(3).toString(), QStringLiteral("nisse needs you"));
        QCOMPARE(m.arguments().at(4).toString(), QStringLiteral("git push origin main"));
    }

    void theNoticeAsksForTheNeedsYouSound()
    {
        const QVariantMap h = hints(DesktopNotify::message(QStringLiteral("t"), QStringLiteral("b")));
        QCOMPARE(h.value(QStringLiteral("sound-name")).toString(), QStringLiteral("nisse-needs-you"));
        QCOMPARE(DesktopNotify::soundName(), QStringLiteral("nisse-needs-you"));
    }

    void theNoticeStaysUrgentAndKeepsItsOpenAction()
    {
        const QDBusMessage m = DesktopNotify::message(QStringLiteral("t"), QStringLiteral("b"));
        const QVariantMap h = hints(m);
        QCOMPARE(h.value(QStringLiteral("desktop-entry")).toString(), QStringLiteral("nisse-panel"));
        QCOMPARE(h.value(QStringLiteral("urgency")).value<uchar>(), uchar(2));
        QCOMPARE(m.arguments().at(5).toStringList(), (QStringList{QStringLiteral("default"), QStringLiteral("Open")}));
    }

    // N-205a: a notice is closed once nothing it announced is still waiting
    void closingIsAFreedesktopCloseNotificationCallWithTheServersId()
    {
        const QDBusMessage m = DesktopNotify::closeMessage(42);
        QCOMPARE(m.service(), QStringLiteral("org.freedesktop.Notifications"));
        QCOMPARE(m.member(), QStringLiteral("CloseNotification"));
        QCOMPARE(m.arguments().size(), 1);
        QCOMPARE(m.arguments().at(0).value<uint>(), uint(42));
    }

    void aCloseBeforeTheServerAnsweredIsDoneWhenItAnswers()
    {
        DesktopNotify d;
        QList<QDBusMessage> sent;
        d.setSender([&sent](const QDBusMessage &m) { sent.append(m); });
        d.close(7); // the server has not said which id notice 7 got yet
        QVERIFY(sent.isEmpty());
        d.shown(7, 99);
        QCOMPARE(sent.size(), 1);
        QCOMPARE(sent[0].member(), QStringLiteral("CloseNotification"));
        QCOMPARE(sent[0].arguments().at(0).value<uint>(), uint(99));
        d.shown(8, 100);
        d.close(8); // known already: closed at once
        QCOMPARE(sent.size(), 2);
        QCOMPARE(sent[1].arguments().at(0).value<uint>(), uint(100));
        d.close(8);
        QCOMPARE(sent.size(), 2); // never closed twice
    }

    // N-704: "Updates Are Ready" offers choices (Install, Later) and is not urgent: no "needs you" sound for it
    void aNoticeCanOfferChoicesAndSaysWhichWasPicked()
    {
        const QStringList choices{QStringLiteral("install"), QStringLiteral("Install"), QStringLiteral("later"), QStringLiteral("Later")};
        const QDBusMessage m = DesktopNotify::message(QStringLiteral("Updates Are Ready"), QStringLiteral("b"), choices, false);
        QCOMPARE(m.arguments().at(5).toStringList(), QStringList({QStringLiteral("default"), QStringLiteral("Open")}) + choices);
        QCOMPARE(hints(m).value(QStringLiteral("urgency")).value<uchar>(), uchar(1));
        QVERIFY(!hints(m).contains(QStringLiteral("sound-name")));

        DesktopNotify d;
        d.setSender([](const QDBusMessage &) {});
        QSignalSpy chosen(&d, &DesktopNotify::actionChosen);
        QSignalSpy opened(&d, &DesktopNotify::activated);
        d.shown(7, 77);
        QMetaObject::invokeMethod(&d, "onActionInvoked", Q_ARG(uint, 77), Q_ARG(QString, QStringLiteral("install")));
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.at(0).at(0).toInt(), 7);
        QCOMPARE(chosen.at(0).at(1).toString(), QStringLiteral("install"));
        QCOMPARE(opened.count(), 0);
        QMetaObject::invokeMethod(&d, "onActionInvoked", Q_ARG(uint, 88), Q_ARG(QString, QStringLiteral("install")));
        QCOMPARE(chosen.count(), 1); // not one of ours
    }

    // review N-812d: Plasma sends the click's activation token (ActivationToken, just before ActionInvoked); passed on, it lets
    // the sidebar take the keyboard. Only our own notices' tokens are passed on.
    void aClickedNoticeHandsOnItsActivationToken()
    {
        DesktopNotify d;
        d.setSender([](const QDBusMessage &) {});
        QSignalSpy token(&d, &DesktopNotify::activationTokenProvided);
        d.shown(1, 55);
        QMetaObject::invokeMethod(&d, "onActivationToken", Q_ARG(uint, 55), Q_ARG(QString, QStringLiteral("tok-1")));
        QMetaObject::invokeMethod(&d, "onActivationToken", Q_ARG(uint, 99), Q_ARG(QString, QStringLiteral("not-ours")));
        QCOMPARE(token.count(), 1);
        QCOMPARE(token.at(0).at(0).toString(), QStringLiteral("tok-1"));
    }
};

QTEST_GUILESS_MAIN(NotifyTest)
#include "tst_notify.moc"
