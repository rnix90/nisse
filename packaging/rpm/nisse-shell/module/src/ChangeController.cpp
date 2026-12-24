// SPDX-License-Identifier: GPL-2.0-or-later
#include "ChangeController.h"

#include "DBusChangeSource.h"

#include <QJsonDocument>
#include <QJsonObject>

ChangeController::ChangeController(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &ChangeController::tick);
}

void ChangeController::componentComplete()
{
    if (!m_source)
        setSource(new DBusChangeSource(this));
}

void ChangeController::setSource(ChangeSource *source)
{
    if (m_source == source)
        return;
    if (m_source)
        disconnect(m_source, nullptr, this, nullptr);
    m_source = source;
    emit sourceChanged();
    if (!m_source)
        return;
    connect(m_source, &ChangeSource::ready, this, [this](const QString &section, int seconds) {
        setSection(section);
        m_seconds = seconds;
        emit secondsLeftChanged();
        setMessage(QString());
        setState(QStringLiteral("keep"));
        m_timer.start();
        emit shown();
    });
    connect(m_source, &ChangeSource::reverted, this, [this](const QString &section, const QString &why) {
        setSection(section);
        m_timer.stop();
        setMessage(why);
        setState(QStringLiteral("idle"));
        emit settled();
    });
}

void ChangeController::setState(const QString &s)
{
    if (m_state != s) {
        m_state = s;
        emit stateChanged();
    }
}

void ChangeController::setSection(const QString &s)
{
    if (!s.isEmpty() && m_section != s) {
        m_section = s;
        emit sectionChanged();
    }
}

void ChangeController::setMessage(const QString &m)
{
    if (m_message != m) {
        m_message = m;
        emit messageChanged();
    }
}

void ChangeController::request(const QString &section, const QString &text)
{
    const QString trimmed = text.trimmed();
    if (!m_source || trimmed.isEmpty())
        return;
    setMessage(QString());
    setSection(section);
    setState(QStringLiteral("working"));
    m_source->begin(section, trimmed, [this](const QString &json) {
        const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
        if (o.value(QStringLiteral("ok")).toBool())
            return; // the daemon says ChangeReady when the AI is done
        const QString why = o.value(QStringLiteral("error")).toString();
        setMessage(why.isEmpty() ? QStringLiteral("The change could not be started.") : why);
        setState(QStringLiteral("idle"));
    });
}

void ChangeController::keep(bool yes)
{
    if (!m_source || m_state != QLatin1String("keep"))
        return;
    m_timer.stop();
    m_source->answer(yes, [this](bool) {
        setState(QStringLiteral("idle"));
        emit settled();
    });
}

void ChangeController::reportLoadProblem()
{
    if (m_source && m_state == QLatin1String("keep"))
        m_source->loadFailed([](bool) {});
}

void ChangeController::tick()
{
    if (m_state != QLatin1String("keep") || m_seconds <= 0)
        return;
    --m_seconds;
    emit secondsLeftChanged();
}
