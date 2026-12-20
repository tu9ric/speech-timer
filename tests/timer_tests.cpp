#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include "timerengine.h"
#include "timerformat.h"
#include "serial.h"
#include "logs.h"
#include "portselection.h"

class TimerTests : public QObject {
    Q_OBJECT
private slots:
    void displayAroundZero_data() {
        QTest::addColumn<qint64>("milliseconds");QTest::addColumn<QString>("expected");
        const QList<QPair<qint64,QString>> cases={{1499,"00:02"},{1000,"00:01"},{999,"00:01"},{1,"00:01"},{0,"00:00"},{-1,"00:00"},{-99,"00:00"},{-999,"00:00"},{-1000,QString::fromUtf8("−00:01")},{-1001,QString::fromUtf8("−00:01")},{-1999,QString::fromUtf8("−00:01")},{-2000,QString::fromUtf8("−00:02")},{-60000,QString::fromUtf8("−01:00")}};
        for(const auto &item:cases)QTest::newRow(qPrintable(QString::number(item.first)))<<item.first<<item.second;
    }
    void displayAroundZero() {
        QFETCH(qint64,milliseconds);QFETCH(QString,expected);
        QCOMPARE(formatTimerTime(milliseconds),expected);
    }
    void lifecycle() {
        qint64 now = 1700000000000;
        TimerEngine timer(nullptr, [&] { return now; });
        QVERIFY(timer.apply({{"event","set_duration"},{"seconds",900}}));
        QCOMPARE(timer.snapshot()["status"].toString(), "ready");
        QVERIFY(timer.apply({{"event","start_pause"}}));
        now += 1234;
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(), 898766);
        QVERIFY(timer.apply({{"event","start_pause"}}));
        now += 20000;
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(), 898766);
        QCOMPARE(timer.snapshot()["status"].toString(), "paused");
        QVERIFY(timer.apply({{"event","extend"}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(), 958766);
        QVERIFY(timer.apply({{"event","resume"}}));
        QCOMPARE(timer.snapshot()["status"].toString(), "running");
        QVERIFY(timer.apply({{"event","reset"}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(), 900000);
        QCOMPARE(timer.snapshot()["status"].toString(), "ready");
    }
    void warningsAndOvertime() {
        qint64 now = 1700000000000;
        TimerEngine timer(nullptr, [&] { return now; });
        QSignalSpy warnings(&timer, &TimerEngine::warning);
        QSignalSpy expired(&timer, &TimerEngine::expired);
        QVERIFY(timer.apply({{"event","set_duration"},{"seconds",900}}));
        QVERIFY(timer.apply({{"event","start"}}));
        now += 600000; timer.tick();
        QCOMPARE(warnings.count(),1);
        QCOMPARE(warnings[0][0].toInt(),300);
        timer.tick(); QCOMPARE(warnings.count(),1);
        now += 180000; timer.tick();
        QCOMPARE(warnings[1][0].toInt(),120);
        now += 60000; timer.tick();
        QCOMPARE(warnings[2][0].toInt(),60);
        now += 60001; timer.tick();
        QCOMPARE(expired.count(),1);
        QCOMPARE(timer.snapshot()["status"].toString(),"expired");
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),-1);
        now += 19999;
        QVERIFY(timer.apply({{"event","extend"},{"seconds",60}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),40000);
        QCOMPARE(timer.snapshot()["status"].toString(),"running");
    }
    void pauseOvertimeAndRestore() {
        qint64 now = 1700000000000;
        QTemporaryDir directory;
        const auto file = directory.filePath("overtime.ini");
        {
            TimerEngine timer(nullptr,[&]{return now;},file);
            QSignalSpy expired(&timer,&TimerEngine::expired);
            QVERIFY(timer.apply({{"event","set_duration"},{"seconds",1}}));
            QVERIFY(timer.apply({{"event","start"}}));
            now += 4500;
            QVERIFY(timer.apply({{"event","start_pause"}}));
            QCOMPARE(expired.count(),1);
            QCOMPARE(timer.snapshot()["status"].toString(),"paused");
            QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),-3500);
            now += 5000;
            QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),-3500);
            QVERIFY(timer.apply({{"event","resume"}}));
            QCOMPARE(timer.snapshot()["status"].toString(),"expired");
            now += 1000; timer.tick();
            QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),-4500);
            QCOMPARE(expired.count(),1);
            QVERIFY(timer.apply({{"event","pause"}}));
        }
        now += 20000;
        TimerEngine restored(nullptr,[&]{return now;},file);
        QCOMPARE(restored.snapshot()["status"].toString(),"paused");
        QCOMPARE(restored.snapshot()["remaining_ms"].toInteger(),-4500);
        QSignalSpy expired(&restored,&TimerEngine::expired);
        QVERIFY(restored.apply({{"event","start_pause"}}));
        QCOMPARE(restored.snapshot()["status"].toString(),"expired");
        restored.tick(); QCOMPARE(expired.count(),0);
        QVERIFY(restored.apply({{"event","pause"}}));
        QVERIFY(restored.apply({{"event","subtract"}}));
        QCOMPARE(restored.snapshot()["remaining_ms"].toInteger(),-64500);
        QVERIFY(restored.apply({{"event","extend"},{"seconds",70}}));
        QVERIFY(restored.apply({{"event","resume"}}));
        QCOMPARE(restored.snapshot()["status"].toString(),"running");
        now += 6000; restored.tick(); QCOMPARE(expired.count(),1);
    }
    void extendRearmsWarning() {
        qint64 now = 1700000000000;
        TimerEngine timer(nullptr, [&] { return now; });
        QSignalSpy warnings(&timer, &TimerEngine::warning);
        QVERIFY(timer.apply({{"event","set_duration"},{"seconds",600}}));
        QVERIFY(timer.apply({{"event","start"}}));
        now += 300000; timer.tick();
        QVERIFY(timer.apply({{"event","extend"},{"seconds",60}}));
        now += 60000; timer.tick();
        QCOMPARE(warnings.count(),2);
        QCOMPARE(warnings[1][0].toInt(),300);
    }
    void subtractTime() {
        qint64 now = 1700000000000;
        TimerEngine timer(nullptr, [&] { return now; });
        QString code;
        QVERIFY(!timer.apply({{"event","subtract"}}, &code));
        QCOMPARE(code,"invalid_state");
        QVERIFY(timer.apply({{"event","set_duration"},{"seconds",600}}));
        QVERIFY(!timer.apply({{"event","subtract"}}, &code));
        QCOMPARE(code,"invalid_state");
        QVERIFY(timer.apply({{"event","start"}}));
        const auto version = timer.snapshot()["version"].toInteger();
        QVERIFY(timer.apply({{"event","subtract"}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),540000);
        QCOMPARE(timer.snapshot()["duration_ms"].toInteger(),600000);
        QCOMPARE(timer.snapshot()["version"].toInteger(),version+1);
        QSignalSpy warnings(&timer,&TimerEngine::warning), expired(&timer,&TimerEngine::expired);
        QVERIFY(timer.apply({{"event","subtract"},{"seconds",500}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),40000);
        QCOMPARE(warnings.count(),3);
        QVERIFY(timer.apply({{"event","pause"}}));
        QVERIFY(timer.apply({{"event","subtract"}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),0);
        QCOMPARE(timer.snapshot()["status"].toString(),"paused");
        QCOMPARE(expired.count(),0);
        QVERIFY(timer.apply({{"event","resume"}}));
        timer.tick();
        QCOMPARE(expired.count(),1);
        QVERIFY(timer.apply({{"event","subtract"}}));
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),-60000);
        QCOMPARE(timer.snapshot()["status"].toString(),"expired");
        QCOMPARE(expired.count(),1);
        QVERIFY(timer.apply({{"event","reset"}}));
        QVERIFY(timer.apply({{"event","start"}}));
        QVERIFY(timer.apply({{"event","subtract"},{"seconds",601}}));
        QCOMPARE(timer.snapshot()["status"].toString(),"expired");
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),-1000);
        QCOMPARE(expired.count(),2);
        for (auto value : {QJsonValue(0),QJsonValue(-60),QJsonValue(86401),QJsonValue(true),QJsonValue("60"),QJsonValue(1.5)}) {
            const auto before=timer.snapshot();
            QVERIFY(!timer.apply({{"event","subtract"},{"seconds",value}},&code));
            QCOMPARE(code,"invalid_seconds");
            QCOMPARE(timer.snapshot(),before);
        }
        QVERIFY(!timer.apply({{"event","subtract"},{"extra",1}},&code));
        QCOMPARE(code,"invalid_command");
    }
    void rejectInvalidCommands() {
        TimerEngine timer;
        QString code;
        QVERIFY(!timer.apply({{"event","start"}}, &code));
        QCOMPARE(code,"invalid_state");
        for (auto value : {QJsonValue(0), QJsonValue(86401), QJsonValue(true), QJsonValue("60"), QJsonValue(1.5)}) {
            QVERIFY(!timer.apply({{"event","set_duration"},{"seconds",value}},&code));
            QCOMPARE(code,"invalid_seconds");
        }
        QVERIFY(!timer.apply({{"event","unknown"}},&code));
        QCOMPARE(code,"invalid_command");
        QVERIFY(!timer.apply({{"event","reset"},{"extra",1}},&code));
        QCOMPARE(code,"invalid_command");
        QCOMPARE(timer.snapshot()["status"].toString(),"idle");
        QCOMPARE(timer.snapshot()["version"].toInteger(),0);
    }
    void persistence() {
        QTemporaryDir directory;
        const QString file=directory.filePath("state.ini");
        qint64 now = 1700000000000;
        {
            TimerEngine timer(nullptr,[&]{return now;},file);
            QVERIFY(timer.apply({{"event","set_duration"},{"seconds",600}}));
            QVERIFY(timer.apply({{"event","start"}}));
        }
        now += 100000;
        {
            TimerEngine timer(nullptr,[&]{return now;},file);
            QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),500000);
            QVERIFY(timer.apply({{"event","pause"}}));
        }
        now += 200000;
        TimerEngine timer(nullptr,[&]{return now;},file);
        QCOMPARE(timer.snapshot()["status"].toString(),"paused");
        QCOMPARE(timer.snapshot()["remaining_ms"].toInteger(),500000);
    }
    void serialFraming() {
        Serial serial;
        QSignalSpy lines(&serial,&Serial::lineReceived);
        QSignalSpy errors(&serial,&Serial::serialError);
        serial.consume("{\"event\":\"sta");
        QCOMPARE(lines.count(),0);
        serial.consume("rt_pause\"}\r\n{\"event\":\"reset\"}\n");
        QCOMPARE(lines.count(),2);
        QCOMPARE(lines[0][0].toByteArray(),QByteArray("{\"event\":\"start_pause\"}"));
        serial.consume(QByteArray(513,'x') + "\n{\"event\":\"get_state\"}\n");
        QCOMPARE(errors.count(),1);
        QCOMPARE(lines.count(),3);
    }
    void stopInEveryState() {
        for (const QString &initial : {"idle","ready","running","paused","expired","overdue"}) {
            qint64 now=1700000000000;
            QTemporaryDir directory;
            const QString file=directory.filePath("stop.ini");
            {
                TimerEngine timer(nullptr,[&]{return now;},file);
                if(initial!="idle")QVERIFY(timer.apply({{"event","set_duration"},{"seconds",600}}));
                if(initial!="idle" && initial!="ready"){
                    QVERIFY(timer.apply({{"event","start"}}));
                    now+=300000;timer.tick();
                    QVERIFY(timer.apply({{"event","extend"},{"seconds",60}}));
                    if(initial=="paused")QVERIFY(timer.apply({{"event","pause"}}));
                    if(initial=="expired" || initial=="overdue")now+=400000;
                    if(initial=="expired")timer.tick();
                }
                const auto version=timer.snapshot()["version"].toInteger();
                QSignalSpy warnings(&timer,&TimerEngine::warning),expired(&timer,&TimerEngine::expired);
                QString code;
                for(const QJsonObject &invalid : {QJsonObject{{"event","stop"},{"seconds",1}},QJsonObject{{"event","stop"},{"extra",true}}}){
                    QVERIFY(!timer.apply(invalid,&code));QCOMPARE(code,"invalid_command");
                    QCOMPARE(timer.snapshot()["version"].toInteger(),version);
                }
                QVERIFY(timer.apply({{"event","stop"}}));
                const auto state=timer.snapshot();
                QCOMPARE(state["status"].toString(),"idle");QCOMPARE(state["phase"].toString(),"waiting");
                QCOMPARE(state["duration_ms"].toInteger(),0);QCOMPARE(state["remaining_ms"].toInteger(),0);
                QVERIFY(state["deadline_utc_ms"].isNull());QVERIFY(state["warnings_fired_seconds"].toArray().isEmpty());
                QCOMPARE(state["version"].toInteger(),version+1);
                QCOMPARE(warnings.count(),0);QCOMPARE(expired.count(),0);
                for(const QString &command : {"start","resume","start_pause","extend"}){
                    QVERIFY(!timer.apply({{"event",command}},&code));QCOMPARE(code,"invalid_state");
                }
                QVERIFY(timer.apply({{"event","stop"}}));
                QCOMPARE(timer.snapshot()["version"].toInteger(),version+2);
            }
            TimerEngine restored(nullptr,[&]{return now;},file);
            QCOMPARE(restored.snapshot()["status"].toString(),"idle");
            QCOMPARE(restored.snapshot()["duration_ms"].toInteger(),0);
            QVERIFY(restored.apply({{"event","set_duration"},{"seconds",900}}));
            QVERIFY(restored.apply({{"event","start"}}));
        }
    }
    void speechCsvJournal() {
        QTemporaryDir directory;
        qint64 now = 0;
        Logs logs(nullptr,directory.path(),[&]{return now;});
        auto state=[](const QString &status,qint64 remaining) { return QJsonObject{{"status",status},{"remaining_ms",remaining}}; };
        logs.observe(state("running",120000));
        now=30000; logs.observe(state("running",90000));
        logs.observe(state("idle",0));
        QVERIFY(logs.rows().isEmpty()); // Exactly 30 seconds must not be recorded.
        logs.observe(state("running",120000));
        now=40000; logs.observe(state("paused",110000));
        now=140000; logs.observe(state("paused",110000));
        QVERIFY(logs.rows().isEmpty()); // A long pause is not speaking time.
        logs.observe(state("running",110000));
        now=160001; logs.observe(state("running",89999));
        QCOMPARE(logs.rows().size(),1);
        QCOMPARE(logs.rows()[0][0],"1");
        QCOMPARE(logs.rows()[0][1],"01:30");
        QCOMPARE(logs.rows()[0][2],"00:30");
        logs.observe(state("paused",89999));
        logs.observe(state("paused",59999));
        QCOMPARE(logs.rows()[0][1],"01:00");
        logs.observe(state("running",89999));
        now=165001; logs.observe(state("running",84999));
        logs.observe(state("idle",0));
        QCOMPARE(logs.rows().size(),1);
        QCOMPARE(logs.rows()[0][1],"01:25"); // stop must preserve the pre-clear remainder.
        QCOMPARE(logs.rows()[0][2],"00:35");
        logs.observe(state("running",10000));
        now+=31001; logs.observe(state("expired",-21001));
        logs.observe(state("ready",10000));
        QCOMPARE(logs.rows().size(),2);
        QCOMPARE(logs.rows()[1][0],"2");
        QCOMPARE(logs.rows()[1][1],QString::fromUtf8("−00:21"));
        QFile file(logs.csvPath()); QVERIFY(file.open(QIODevice::ReadOnly));
        const auto csv=file.readAll();
        QVERIFY(csv.startsWith(QByteArray("\xEF\xBB\xBF")));
        QVERIFY(csv.contains(";")); QVERIFY(csv.contains("\r\n"));
        QVERIFY(QString::fromUtf8(csv).contains("Номер выступления;Оставшееся время"));
        Logs restored(nullptr,directory.path(),[&]{return now;});
        QCOMPARE(restored.rows(),logs.rows());
        restored.observe(state("running",60000)); now+=31001;
        restored.observe(state("running",28999)); restored.finish();
        QCOMPARE(restored.rows().last()[0],"3");
        QVERIFY(restored.exportCsv(directory.filePath("export.csv")));
    }
    void automaticPortSelection() {
        QVERIFY(isCp210xPort("Silicon Labs CP210x"));
        QVERIFY(isCp210xPort("silicon labs cp210x usb to uart bridge"));
        QVERIFY(isCp210xPort({}, {}, 0x10c4));
        QVERIFY(!isCp210xPort("STM32 Virtual COM Port",{},0x0483));
        QVERIFY(timerProbePorts({}).isEmpty());
        QCOMPARE(timerProbePorts({{"COM1",false,false}}),QStringList{"COM1"});
        const QList<TimerPortCandidate> ports{{"COM1",false,false},{"COM6",false,true},{"COM5",true,true},{"COM7",true,true}};
        QCOMPARE(timerProbePorts(ports),(QStringList{"COM5","COM7","COM6","COM1"}));
        QCOMPARE(timerProbePorts(ports,"COM6"),(QStringList{"COM5","COM7","COM6","COM1"}));
        QCOMPARE(timerProbePorts(ports,"COM9"),timerProbePorts(ports));
        const QList<TimerPortCandidate> cpPorts{{"COM5",false,true,true},{"COM8",true,true,false},{"COM9",false,true,true}};
        QCOMPARE(timerProbePorts(cpPorts,"COM8"),(QStringList{"COM5","COM9","COM8"}));
        QCOMPARE(timerProbePorts(cpPorts,"COM9"),(QStringList{"COM9","COM5","COM8"}));
    }
    void csvSecondsMigration() {
        QTemporaryDir directory;
        QFile file(directory.filePath("speeches.csv"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QString::fromUtf8("Номер выступления;Оставшееся время;Длительность, сек;Начало выступления\r\n1;00:05;125;2026-12-01 10:00:00\r\n").toUtf8());
        file.close();
        Logs logs(nullptr,directory.path());
        QCOMPARE(logs.rows().size(),1);
        QCOMPARE(logs.rows()[0][2],"02:05");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto csv=QString::fromUtf8(file.readAll());
        QVERIFY(csv.contains("Длительность (мм:сс)"));
        QVERIFY(csv.contains(";02:05;"));
    }
    void wireBudget() {
        TimerEngine timer;
        QVERIFY(timer.apply({{"event","set_duration"},{"seconds",86400}}));
        const QByteArray frame=QJsonDocument(QJsonObject{{"type","state"},{"data",timer.snapshot()}}).toJson(QJsonDocument::Compact)+'\n';
        QVERIFY(frame.size()*2*10 < Serial::BaudRate*0.8);
    }
};
QTEST_GUILESS_MAIN(TimerTests)
#include "timer_tests.moc"
