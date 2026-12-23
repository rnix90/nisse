// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 9: the Automations widget lists the AI's quiet jobs (the daemon's ListJobs, one JSON object per string).
#include "JobsModel.h"

#include <QtTest>

class JobsModelTest : public QObject
{
    Q_OBJECT
private slots:
    void parsesTheDaemonsJobStrings()
    {
        const QStringList raw = {
            R"({"name":"weekly-cleanup","purpose":"Clears the downloads folder","schedule":"Mon *-*-* 09:00","command":"x","session":null,"created":"2026-12-01","last":{"result":"ok","exit":0,"finished":"2026-12-21","tail":""}})",
            R"({"name":"new-one","purpose":"Not run yet","schedule":"daily","command":"y","session":"s1","created":"2026-12-22","last":null})",
            R"({"name":"broken","purpose":"Fails","schedule":"hourly","command":"z","session":null,"created":"2026-12-02","last":{"result":"failed","exit":2,"finished":"2026-12-22","tail":"boom"}})",
            "not json",
            R"({"purpose":"no name"})"};
        const auto jobs = JobsModel::parse(raw);
        QCOMPARE(jobs.size(), 3);
        QCOMPARE(jobs[0].name, QString("weekly-cleanup"));
        QCOMPARE(jobs[0].schedule, QString("Mon *-*-* 09:00"));
        QCOMPARE(jobs[0].status, QString("Last run worked."));
        QCOMPARE(jobs[1].status, QString("Not run yet."));
        QCOMPARE(jobs[2].status, QString("Last run failed (exit 2)."));
        QVERIFY(jobs[2].failed);
        QVERIFY(!jobs[0].failed);
    }

    void aModelFedWithJobsShowsThem()
    {
        JobsModel m;
        m.setJobs(JobsModel::parse({R"({"name":"a","purpose":"P","schedule":"daily","command":"c","session":null,"created":"d","last":null})"}));
        QCOMPARE(m.rowCount(), 1);
        QCOMPARE(m.data(m.index(0), JobsModel::NameRole).toString(), QString("a"));
        QCOMPARE(m.data(m.index(0), JobsModel::PurposeRole).toString(), QString("P"));
        QCOMPARE(m.data(m.index(0), JobsModel::StatusRole).toString(), QString("Not run yet."));
        QCOMPARE(m.count(), 1);
    }
};

QTEST_GUILESS_MAIN(JobsModelTest)
#include "tst_jobsmodel.moc"
