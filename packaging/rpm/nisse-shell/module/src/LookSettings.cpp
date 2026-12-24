// SPDX-License-Identifier: GPL-2.0-or-later
#include "LookSettings.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace
{
const QColor kInk(0x1b, 0x23, 0x30); // the dark text on accent buttons, and the shell's base

// WCAG relative luminance and contrast ratio
qreal luminance(const QColor &c)
{
    auto lin = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}
qreal contrast(const QColor &a, const QColor &b)
{
    const qreal la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
} // namespace

LookSettings::LookSettings(QObject *parent)
    : QObject(parent)
{
    m_path = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/nisse/shell/sections/layout/look.json");
    useDefaults();
    reload();
}

void LookSettings::useDefaults()
{
    m_order = {QStringLiteral("applications"), QStringLiteral("actions")};
    m_applicationsShare = m_actionsShare = m_textScale = 1;
    m_spacing = QStringLiteral("normal");
    // the Ember palette as shipped (assets/palette/ember.json, the dark set)
    m_accent = QColor(QStringLiteral("#e0623f"));
    m_accentHover = QColor(QStringLiteral("#e37353"));
    m_accentPressed = QColor(QStringLiteral("#bd573c"));
    m_accentText = QColor(QStringLiteral("#f28463"));
    m_problem.clear();
}

qreal LookSettings::gapFactor() const
{
    if (m_spacing == QLatin1String("compact"))
        return 0.6;
    if (m_spacing == QLatin1String("roomy"))
        return 1.4;
    return 1.0;
}

void LookSettings::setPath(const QString &path)
{
    if (m_path == path)
        return;
    m_path = path;
    emit pathChanged();
    reload();
}

void LookSettings::reload()
{
    useDefaults();
    QFile f(m_path);
    if (f.open(QIODevice::ReadOnly)) {
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
        // Read into copies first: a file that is not understood changes nothing.
        QString problem;
        QStringList order = m_order;
        qreal appShare = m_applicationsShare, actShare = m_actionsShare, scale = m_textScale;
        QString spacing = m_spacing;
        QColor accent = m_accent, hover = m_accentHover, pressed = m_accentPressed, text = m_accentText;
        const auto number = [&](const QJsonObject &o, const char *key, qreal low, qreal high, qreal &into) {
            const QString k = QString::fromLatin1(key);
            if (!o.contains(k))
                return;
            if (!o.value(k).isDouble()) {
                problem = k + QStringLiteral(" must be a number");
                return;
            }
            into = std::clamp(o.value(k).toDouble(), low, high);
        };
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            problem = QStringLiteral("look.json is not a JSON object");
        } else {
            const QJsonObject o = doc.object();
            if (o.contains(QStringLiteral("order"))) {
                QStringList got;
                const QJsonValue v = o.value(QStringLiteral("order"));
                if (v.isArray())
                    for (const QJsonValue &e : v.toArray())
                        got << e.toString();
                QStringList sorted = got;
                sorted.sort();
                if (!v.isArray() || sorted != QStringList({QStringLiteral("actions"), QStringLiteral("applications")}))
                    problem = QStringLiteral("order must list actions and applications once each");
                else
                    order = got;
            }
            if (problem.isEmpty())
                number(o, "applicationsShare", 0.5, 2.0, appShare);
            if (problem.isEmpty())
                number(o, "actionsShare", 0.5, 2.0, actShare);
            if (problem.isEmpty())
                number(o, "textScale", 0.8, 1.5, scale);
            if (problem.isEmpty() && o.contains(QStringLiteral("spacing"))) {
                const QString s = o.value(QStringLiteral("spacing")).toString();
                if (s == QLatin1String("compact") || s == QLatin1String("normal") || s == QLatin1String("roomy"))
                    spacing = s;
                else
                    problem = QStringLiteral("spacing must be compact, normal or roomy");
            }
            if (problem.isEmpty() && o.contains(QStringLiteral("accent"))) {
                static const QRegularExpression hex(QStringLiteral("^#[0-9a-fA-F]{6}$"));
                const QString s = o.value(QStringLiteral("accent")).toString();
                if (!hex.match(s).hasMatch()) {
                    problem = QStringLiteral("accent must be a color like #e0623f");
                } else if (contrast(QColor(s), kInk) < 4.0) {
                    // buttons in the accent carry dark text, and the accent marks the focus on a dark shell: a color too dark or too light for either is refused
                    problem = QStringLiteral("accent is too dark or too light to read");
                } else {
                    accent = QColor(s);
                    if (accent != QColor(QStringLiteral("#e0623f"))) {
                        hover = accent.lighter(106);
                        pressed = accent.darker(115);
                        text = accent.lighter(120);
                    }
                }
            }
            if (problem.isEmpty() && accent != QColor(QStringLiteral("#e0623f")) && contrast(accent, kInk) < 4.0)
                problem = QStringLiteral("accent is too dark or too light to read");
        }
        if (problem.isEmpty()) {
            m_order = order;
            m_applicationsShare = appShare;
            m_actionsShare = actShare;
            m_textScale = scale;
            m_spacing = spacing;
            m_accent = accent;
            m_accentHover = hover;
            m_accentPressed = pressed;
            m_accentText = text;
        } else {
            m_problem = problem;
        }
    }
    emit changed();
}
