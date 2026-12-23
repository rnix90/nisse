// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// A stand-in for the daemon's "Change This" calls (tests only).
#include "ChangeController.h"

class FakeChangeSource : public ChangeSource
{
    Q_OBJECT
public:
    QString lastSection, lastText;
    QList<bool> answers;
    int loadFailedCalls = 0;
    QString beginReply = QStringLiteral(R"({"ok":true,"session":"s1"})");

    void begin(const QString &section, const QString &text, std::function<void(const QString &)> done) override
    {
        lastSection = section;
        lastText = text;
        done(beginReply);
    }
    void answer(bool keep, std::function<void(bool)> done) override
    {
        answers << keep;
        done(true);
    }
    void loadFailed(std::function<void(bool)> done) override
    {
        loadFailedCalls++;
        done(true);
    }
    Q_INVOKABLE void emitReady(const QString &section, int seconds) { emit ready(section, seconds); }
    Q_INVOKABLE void emitReverted(const QString &section, const QString &why) { emit reverted(section, why); }
    Q_INVOKABLE QString requestedText() const { return lastText; }
    Q_INVOKABLE QString requestedSection() const { return lastSection; }
    Q_INVOKABLE int answerCount() const { return int(answers.size()); }
    Q_INVOKABLE bool lastAnswer() const { return !answers.isEmpty() && answers.last(); }
    Q_INVOKABLE int loadFailedCount() const { return loadFailedCalls; }
    Q_INVOKABLE void reset()
    {
        lastSection.clear();
        lastText.clear();
        answers.clear();
        loadFailedCalls = 0;
    }
};
