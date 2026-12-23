// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ChangeController.h"

class DBusChangeSource : public ChangeSource
{
    Q_OBJECT
public:
    explicit DBusChangeSource(QObject *parent = nullptr);
    void begin(const QString &section, const QString &text, std::function<void(const QString &json)> done) override;
    void answer(bool keep, std::function<void(bool ok)> done) override;
    void loadFailed(std::function<void(bool ok)> done) override;
private slots:
    void onReady(const QString &section, int seconds) { emit ready(section, seconds); }
    void onReverted(const QString &section, const QString &why) { emit reverted(section, why); }
};
