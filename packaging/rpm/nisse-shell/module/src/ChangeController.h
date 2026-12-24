// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QQmlParserStatus>
#include <QTimer>
#include <functional>

// The daemon's "Change This" calls (ChangeSection, KeepChange, ChangeLoadFailed and the signals ChangeReady and ChangeReverted); a stand-in in the tests.
class ChangeSource : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
public:
    using QObject::QObject;
    virtual void begin(const QString &section, const QString &text, std::function<void(const QString &json)> done) = 0;
    virtual void answer(bool keep, std::function<void(bool ok)> done) = 0;
    virtual void loadFailed(std::function<void(bool ok)> done) = 0;
signals:
    void ready(const QString &section, int seconds);
    void reverted(const QString &section, const QString &why);
};

// The person's side of "Change This" (N-940): state idle, working (the AI is editing the staged copy), keep (the new version is live and Keep? is waiting, with a
// countdown). The shell reloads its widgets on `shown` and `settled`; a widget that fails to load is reported with reportLoadProblem().
class ChangeController : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY secondsLeftChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    // the section the last request, or the change that is live, belongs to ("widgets", "layout"): each column shows the bar only for its own
    Q_PROPERTY(QString section READ section NOTIFY sectionChanged)
    // The daemon unless one is given (tests give a stand-in)
    Q_PROPERTY(ChangeSource *source READ source WRITE setSource NOTIFY sourceChanged)
public:
    explicit ChangeController(QObject *parent = nullptr);
    QString state() const { return m_state; }
    int secondsLeft() const { return m_seconds; }
    QString message() const { return m_message; }
    QString section() const { return m_section; }
    void setSource(ChangeSource *source);
    ChangeSource *source() const { return m_source; }
    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE void request(const QString &section, const QString &text);
    Q_INVOKABLE void keep(bool yes);
    Q_INVOKABLE void reportLoadProblem();
    Q_INVOKABLE void dismissMessage() { setMessage(QString()); }
    void tick(); // one second of the countdown (a timer calls it)

signals:
    void sourceChanged();
    void stateChanged();
    void secondsLeftChanged();
    void messageChanged();
    void sectionChanged();
    void shown();   // the new version is live: reload the widgets
    void settled(); // the change was kept or undone: reload the widgets

private:
    void setState(const QString &s);
    void setMessage(const QString &m);
    void setSection(const QString &s);
    ChangeSource *m_source = nullptr;
    QString m_state = QStringLiteral("idle");
    QString m_message;
    QString m_section;
    int m_seconds = 0;
    QTimer m_timer;
};
