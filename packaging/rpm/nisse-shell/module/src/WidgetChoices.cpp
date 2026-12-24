// SPDX-License-Identifier: GPL-2.0-or-later
#include "WidgetChoices.h"

#include "DBusInboxSource.h"

#include <QJsonDocument>
#include <QJsonObject>

void WidgetChoices::componentComplete()
{
    if (!m_source)
        setSource(new DBusInboxSource(this));
}

void WidgetChoices::setSource(InboxSource *source)
{
    if (m_source == source)
        return;
    if (m_source)
        disconnect(m_source, nullptr, this, nullptr);
    m_source = source;
    if (m_source)
        connect(m_source, &InboxSource::changed, this, &WidgetChoices::refresh);
    emit sourceChanged();
    refresh();
}

void WidgetChoices::refresh()
{
    if (!m_source)
        return;
    m_source->widgetChoices([this](const QString &json) {
        const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
        if (!doc.isObject())
            return; // no answer: what is on the screen stays
        const QVariantMap choices = doc.object().toVariantMap();
        if (choices != m_choices) {
            m_choices = choices;
            emit choicesChanged();
        }
    });
}

void WidgetChoices::choose(const QString &widget, bool shown)
{
    if (m_source)
        m_source->setWidgetShown(widget, shown, [this](bool) { refresh(); });
}
