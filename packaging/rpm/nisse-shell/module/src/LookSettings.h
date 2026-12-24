// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>

// The look of the AI Native shell (N-940g, level 2 of "Change This"): one small file in the person's `layout` section folder. The shipped look is what a missing file gives.
//
//   { "order": ["actions", "applications"], "applicationsShare": 1.0, "actionsShare": 1.0,
//     "textScale": 1.0, "spacing": "compact" | "normal" | "roomy", "accent": "#rrggbb" }
//
// Every field is optional. A number out of range is brought into range. A file that is not understood is not used at all and problem() says why, so the shell can report a
// load failure and "Change This" puts the old version back. The Activations column is the nisse panel, so it has no setting here.
class LookSettings : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Look)
    QML_SINGLETON
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QStringList order READ order NOTIFY changed)
    Q_PROPERTY(qreal applicationsShare READ applicationsShare NOTIFY changed)
    Q_PROPERTY(qreal actionsShare READ actionsShare NOTIFY changed)
    Q_PROPERTY(qreal textScale READ textScale NOTIFY changed)
    Q_PROPERTY(QString spacing READ spacing NOTIFY changed)
    Q_PROPERTY(qreal gapFactor READ gapFactor NOTIFY changed)
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentHover READ accentHover NOTIFY changed)
    Q_PROPERTY(QColor accentPressed READ accentPressed NOTIFY changed)
    Q_PROPERTY(QColor accentText READ accentText NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    explicit LookSettings(QObject *parent = nullptr);

    QString path() const { return m_path; }
    void setPath(const QString &path);
    QStringList order() const { return m_order; }
    qreal applicationsShare() const { return m_applicationsShare; }
    qreal actionsShare() const { return m_actionsShare; }
    qreal textScale() const { return m_textScale; }
    QString spacing() const { return m_spacing; }
    qreal gapFactor() const;
    QColor accent() const { return m_accent; }
    QColor accentHover() const { return m_accentHover; }
    QColor accentPressed() const { return m_accentPressed; }
    QColor accentText() const { return m_accentText; }
    QString problem() const { return m_problem; }

    // Reads the file again (the shell calls it when a change is shown and when one is settled)
    Q_INVOKABLE void reload();

signals:
    void pathChanged();
    void changed();

private:
    void useDefaults();
    QString m_path;
    QStringList m_order;
    qreal m_applicationsShare = 1;
    qreal m_actionsShare = 1;
    qreal m_textScale = 1;
    QString m_spacing;
    QColor m_accent, m_accentHover, m_accentPressed, m_accentText;
    QString m_problem;
};
