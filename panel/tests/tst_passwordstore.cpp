// SPDX-License-Identifier: GPL-2.0-or-later
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QtTest>

#include "PasswordStore.h"

// A stand-in for the screen service: one JSON line in, one out. It keeps what it was asked.
class Service : public QObject
{
public:
    QLocalServer server;
    QList<QJsonObject> asked;
    QStringList names;
    QString refuse;

    explicit Service(const QString &path)
    {
        server.listen(path);
        connect(&server, &QLocalServer::newConnection, this, [this] {
            QLocalSocket *socket = server.nextPendingConnection();
            connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
                if (socket->canReadLine())
                    answer(socket, QJsonDocument::fromJson(socket->readLine()).object());
            });
        });
    }

    void answer(QLocalSocket *socket, const QJsonObject &request)
    {
        asked << request;
        const QString op = request.value("op").toString();
        QJsonObject reply{{"id", request.value("id")}, {"ok", true}, {"result", QJsonObject{}}};
        if (op == "password_list") {
            reply["result"] = QJsonObject{{"names", QJsonArray::fromStringList(names)}};
        } else if (!refuse.isEmpty()) {
            reply = QJsonObject{{"id", request.value("id")}, {"ok", false},
                                {"error", QJsonObject{{"kind", "invalid"}, {"message", refuse}}}};
        } else if (op == "password_set") {
            names << request.value("name").toString();
        } else if (op == "password_remove") {
            names.removeAll(request.value("name").toString());
        }
        socket->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
        socket->flush();
    }
};

class TestPasswordStore : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
    QString path(const char *name) { return dir.filePath(QString::fromLatin1(name)); }

private slots:
    void listsTheNames()
    {
        Service service(path("list"));
        service.names = {"login"};
        PasswordStore store(path("list"));
        store.refresh();
        QTRY_COMPARE(store.names(), QStringList{"login"});
        QCOMPARE(store.error(), QString());
    }

    void savingSendsTheValueThenReadsTheListAgain()
    {
        Service service(path("save"));
        PasswordStore store(path("save"));
        QSignalSpy saved(&store, &PasswordStore::saved);
        store.save("wifi", "Secretive1");
        QTRY_COMPARE(saved.count(), 1);
        QCOMPARE(service.asked.first().value("op").toString(), QString("password_set"));
        QCOMPARE(service.asked.first().value("name").toString(), QString("wifi"));
        QCOMPARE(service.asked.first().value("value").toString(), QString("Secretive1"));
        QTRY_COMPARE(store.names(), QStringList{"wifi"});
    }

    void removingReadsTheListAgain()
    {
        Service service(path("remove"));
        service.names = {"login", "wifi"};
        PasswordStore store(path("remove"));
        store.remove("login");
        QTRY_COMPARE(store.names(), QStringList{"wifi"});
        QCOMPARE(service.asked.first().value("op").toString(), QString("password_remove"));
    }

    void aRefusalIsShownAndNothingCountsAsSaved()
    {
        Service service(path("refuse"));
        service.refuse = "A name is 1 to 40 letters.";
        PasswordStore store(path("refuse"));
        QSignalSpy saved(&store, &PasswordStore::saved);
        store.save("Bad", "x");
        QTRY_COMPARE(store.error(), QString("A name is 1 to 40 letters."));
        QCOMPARE(saved.count(), 0);
        // The next thing that works clears it.
        service.refuse.clear();
        store.save("good", "x");
        QTRY_COMPARE(store.error(), QString());
    }

    void noServiceSaysSo()
    {
        PasswordStore store(path("nothing-here"));
        store.save("login", "x");
        QTRY_COMPARE(store.error(), QString("The screen service did not answer."));
    }
};

QTEST_MAIN(TestPasswordStore)
#include "tst_passwordstore.moc"
