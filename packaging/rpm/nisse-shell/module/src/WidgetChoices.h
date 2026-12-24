// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "InboxModel.h"

#include <QVariantMap>

// The widgets the person turned on or off, kept by the daemon so a paired phone shares them (N-940d): widget id to true or false. One that is not here was never chosen since
// the daemon keeps them, and follows the shell's own setting.
class WidgetChoices : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QVariantMap choices READ choices NOTIFY choicesChanged)
    // The daemon unless one is given (tests give a stand-in)
    Q_PROPERTY(InboxSource *source READ source WRITE setSource NOTIFY sourceChanged)
public:
    using QObject::QObject;
    QVariantMap choices() const { return m_choices; }
    InboxSource *source() const { return m_source; }
    void setSource(InboxSource *source);
    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE void choose(const QString &widget, bool shown);

signals:
    void choicesChanged();
    void sourceChanged();

private:
    void refresh();
    InboxSource *m_source = nullptr;
    QVariantMap m_choices;
};
