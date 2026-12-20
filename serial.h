#ifndef SERIAL_H
#define SERIAL_H
#include <QObject>
#include <QSerialPort>
#include <QTimer>
#include <QStringList>

class Serial : public QObject {
    Q_OBJECT
public:
    explicit Serial(QObject *parent = nullptr);
    bool isOpen() const { return port->isOpen() && !probing; }
    void writeCOM(QString name);
    void writeBitrate(QString value);
    bool writeData(QString data);
    void disconnectPort();
    void consume(const QByteArray &data);
    void probePorts(const QStringList &names);
    static constexpr int ProbeTimeoutMs = 1500;
    static constexpr int BaudRate = 57600;
    int baudRate() const { return currentBaudRate; }
    static QList<int> supportedBaudRates();
signals:
    void lineReceived(QByteArray line);
    void connectionStatusChanged(bool connected);
    void dataRecivied(QByteArray line);
    void dataTransmitted(QByteArray line);
    void serialError(QString detail);
    void activityTimedOut();
    void bitrateChanged(int baud);
    void probePortChanged(QString name);
    void autoConnectionFinished(QString name);
private slots:
    void readData();
private:
    void openRequestedPort();
    void nextProbe();
    QSerialPort *port;
    QByteArray buffer;
    bool dropping = false;
    bool requested = false;
    bool opening = false;
    QString requestedPort;
    QString lastError;
    int currentBaudRate = BaudRate;
    bool probing = false;
    QStringList probeQueue;
    QTimer probeTimer;
    QTimer watchdogTimer;
    QTimer reconnectTimer;
};
#endif
