#include <QtTest>
#include <QSignalSpy>
#include <pty.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include "serial.h"

struct VirtualPort {
    int master = -1, slave = -1;
    QString name;
    QByteArray received;
    VirtualPort() {
        char path[256]{};
        if (openpty(&master,&slave,path,nullptr,nullptr) == 0) {
            name = QString::fromLocal8Bit(path);
            fcntl(master,F_SETFL,O_NONBLOCK);
        }
    }
    ~VirtualPort() { if (master>=0) ::close(master); if (slave>=0) ::close(slave); }
    QByteArray read() {
        char bytes[4096]; ssize_t count;
        while ((count=::read(master,bytes,sizeof(bytes)))>0) received.append(bytes,count);
        return received;
    }
    void send(const QByteArray &bytes) { QCOMPARE(::write(master,bytes.constData(),bytes.size()),ssize_t(bytes.size())); }
};
class SerialProbeTests : public QObject {
    Q_OBJECT
private slots:
    void sequentialProbe() {
        VirtualPort silent, wrong, valid, unused;
        QVERIFY(!silent.name.isEmpty() && !wrong.name.isEmpty() && !valid.name.isEmpty());
        Serial serial;
        QSignalSpy finished(&serial,&Serial::autoConnectionFinished);
        QSignalSpy lines(&serial,&Serial::lineReceived);
        QSignalSpy candidates(&serial,&Serial::probePortChanged);
        serial.probePorts({"/dev/nonexistent-timer-test",silent.name,wrong.name,valid.name,unused.name});
        QTRY_COMPARE(silent.read(),QByteArray("Test connection\n"));
        QVERIFY(!serial.isOpen());
        struct termios settings{}; QVERIFY(tcgetattr(silent.slave,&settings)==0);
        QCOMPARE(cfgetospeed(&settings),speed_t(B57600));
        QVERIFY(!serial.writeData("must not be sent\n"));
        QTRY_COMPARE_WITH_TIMEOUT(wrong.read(),QByteArray("Test connection\n"),3000);
        wrong.send("Other device\r\n");
        QTRY_COMPARE(valid.read(),QByteArray("Test connection\n"));
        valid.send("Ti"); QTest::qWait(30);
        QCOMPARE(finished.count(),0); QVERIFY(!serial.isOpen());
        valid.send("mer\r\n{\"event\":\"get_state\"}\n");
        QTRY_COMPARE(finished.count(),1);
        QCOMPARE(finished[0][0].toString(),valid.name);
        QVERIFY(serial.isOpen());
        QCOMPARE(candidates.count(),4);
        QTRY_COMPARE(lines.count(),1);
        QCOMPARE(lines[0][0].toByteArray(),QByteArray("{\"event\":\"get_state\"}"));
        QCOMPARE(unused.read(),QByteArray());
        QVERIFY(serial.writeData("normal data\n"));
        QTRY_COMPARE(valid.read(),QByteArray("Test connection\nnormal data\n"));
        serial.writeBitrate("9600");
        QCOMPARE(serial.baudRate(),9600);
        QVERIFY(tcgetattr(valid.slave,&settings)==0);
        QCOMPARE(cfgetospeed(&settings),speed_t(B9600));
        serial.writeBitrate("invalid");
        QCOMPARE(serial.baudRate(),9600);
        serial.disconnectPort(); serial.writeCOM(valid.name);
        QVERIFY(serial.isOpen());
        QVERIFY(tcgetattr(valid.slave,&settings)==0);
        QCOMPARE(cfgetospeed(&settings),speed_t(B9600));
    }
    void changedBaudRestartsProbe() {
        VirtualPort candidate;
        Serial serial;
        serial.writeBitrate("9600");
        serial.probePorts({candidate.name});
        QTRY_COMPARE(candidate.read(),QByteArray("Test connection\n"));
        serial.writeBitrate("115200");
        QTRY_COMPARE(candidate.read(),QByteArray("Test connection\nTest connection\n"));
        struct termios settings{}; QVERIFY(tcgetattr(candidate.slave,&settings)==0);
        QCOMPARE(cfgetospeed(&settings),speed_t(B115200));
        candidate.send("Timer\n");
        QTRY_VERIFY(serial.isOpen());
        QCOMPARE(serial.baudRate(),115200);
    }
    void rejectWrongCaseAndReportFailure() {
        VirtualPort wrong;
        Serial serial;
        QSignalSpy finished(&serial,&Serial::autoConnectionFinished);
        QSignalSpy lines(&serial,&Serial::lineReceived);
        serial.probePorts({wrong.name});
        QTRY_COMPARE(wrong.read(),QByteArray("Test connection\n"));
        wrong.send("timer\n");
        QTRY_COMPARE(finished.count(),1);
        QVERIFY(finished[0][0].toString().isEmpty());
        QVERIFY(!serial.isOpen()); QCOMPARE(lines.count(),0);
    }
    void manualSelectionCancelsProbe() {
        VirtualPort first, second;
        Serial serial;
        QSignalSpy finished(&serial,&Serial::autoConnectionFinished);
        serial.probePorts({first.name,second.name});
        QTRY_COMPARE(first.read(),QByteArray("Test connection\n"));
        serial.writeCOM(second.name);
        QVERIFY(serial.isOpen());
        QTest::qWait(Serial::ProbeTimeoutMs+100);
        QCOMPARE(second.read(),QByteArray());
        QCOMPARE(finished.count(),0);
    }
};
QTEST_GUILESS_MAIN(SerialProbeTests)
#include "serial_probe_tests.moc"
