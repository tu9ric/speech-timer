#include "serial.h"

Serial::Serial(QObject *parent) : QObject(parent), port(new QSerialPort(this)) {
    // Connect once; reopening a COM port must not duplicate readyRead handlers.
    connect(port, &QSerialPort::readyRead, this, &Serial::readData);
    connect(port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError error) {
        if (error != QSerialPort::ResourceError || opening) return;
        watchdogTimer.stop();
        port->close();
        buffer.clear(); dropping = false;
        if (probing) { probeTimer.start(0); return; }
        emit connectionStatusChanged(false);
        emit serialError(port->errorString());
    });
    watchdogTimer.setSingleShot(true);
    watchdogTimer.setInterval(3000);
    connect(&watchdogTimer, &QTimer::timeout, this, &Serial::activityTimedOut);
    probeTimer.setSingleShot(true);
    connect(&probeTimer, &QTimer::timeout, this, &Serial::nextProbe);
    reconnectTimer.setInterval(1000);
    connect(&reconnectTimer, &QTimer::timeout, this, [this] { if (requested && !port->isOpen()) openRequestedPort(); });
    reconnectTimer.start();
}
void Serial::writeCOM(QString name) {
    disconnectPort();
    if (name.trimmed().isEmpty()) { emit serialError("Выберите COM-порт"); return; }
    requestedPort = name.trimmed(); requested = true;
    openRequestedPort();
}
void Serial::disconnectPort() {
    probing = false; probeTimer.stop(); probeQueue.clear();
    requested = false; watchdogTimer.stop(); port->close(); buffer.clear(); dropping = false;
    emit connectionStatusChanged(false);
}
void Serial::probePorts(const QStringList &names) {
    disconnectPort();
    probeQueue = names;
    probeQueue.removeDuplicates();
    probing = true;
    nextProbe();
}
void Serial::nextProbe() {
    if (!probing) return;
    probeTimer.stop();
    port->close(); buffer.clear(); dropping = false;
    if (probeQueue.isEmpty()) {
        probing = false;
        emit autoConnectionFinished({});
        return;
    }
    requestedPort = probeQueue.takeFirst();
    emit probePortChanged(requestedPort);
    openRequestedPort();
    if (!port->isOpen()) { probeTimer.start(0); return; }
    const QByteArray request("Test connection\n");
    if (port->write(request) != request.size()) { probeTimer.start(0); return; }
    emit dataTransmitted(request.trimmed());
    probeTimer.start(ProbeTimeoutMs);
}
void Serial::openRequestedPort() {
    port->setPortName(requestedPort);
    port->setBaudRate(currentBaudRate);
    port->setDataBits(QSerialPort::Data8);
    port->setParity(QSerialPort::NoParity);
    port->setStopBits(QSerialPort::OneStop);
    port->setFlowControl(QSerialPort::NoFlowControl);
    opening = true;
    const bool success = port->open(QIODevice::ReadWrite);
    opening = false;
    if (success) {
        lastError.clear();
        if (probing) return;
        watchdogTimer.start();
        emit connectionStatusChanged(true);
    } else if (!probing && lastError != port->errorString()) {
        lastError = port->errorString();
        emit serialError(lastError);
    }
}
QList<int> Serial::supportedBaudRates() {
    return {600,1200,2400,4800,9600,14400,19200,28800,38400,56000,57600,115200,128000,256000};
}
void Serial::writeBitrate(QString value) {
    bool valid = false; const int baud = value.toInt(&valid);
    if (!valid || !supportedBaudRates().contains(baud)) {
        emit serialError("Неподдерживаемая скорость UART"); emit bitrateChanged(currentBaudRate); return;
    }
    if (probing) {
        const QStringList candidates = QStringList{requestedPort} + probeQueue;
        currentBaudRate = baud; emit bitrateChanged(baud);
        probePorts(candidates); return;
    }
    if (port->isOpen() && !port->setBaudRate(baud)) {
        emit serialError("Не удалось изменить скорость UART: " + port->errorString());
        emit bitrateChanged(currentBaudRate); return;
    }
    currentBaudRate = baud;
    buffer.clear(); dropping = false;
    emit bitrateChanged(baud);
}
bool Serial::writeData(QString data) {
    if (!isOpen()) return false;
    if (port->bytesToWrite() > 2048) { emit serialError("Буфер UART занят: уменьшите частоту команд"); return false; }
    const QByteArray bytes = data.toUtf8();
    if (port->write(bytes) != bytes.size()) { emit serialError(port->errorString()); return false; }
    emit dataTransmitted(bytes.trimmed());
    return true;
}
void Serial::readData() { consume(port->readAll()); }
void Serial::consume(const QByteArray &data) {
    for (char byte : data) {
        if (byte == '\n') {
            if (dropping) { dropping = false; buffer.clear(); continue; }
            const QByteArray line = buffer.trimmed();
            buffer.clear();
            if (line.isEmpty()) continue;
            emit dataRecivied(line);
            if (probing) {
                if (line != "Timer") {
                    port->close(); probeTimer.start(0);
                    return;
                }
                probeTimer.stop(); probeQueue.clear(); probing = false;
                requested = true; watchdogTimer.start();
                emit autoConnectionFinished(requestedPort);
                emit connectionStatusChanged(true);
            } else {
                watchdogTimer.start();
                emit lineReceived(line);
            }
        } else if (!dropping) {
            buffer.append(byte);
            if (buffer.size() > 512) {
                buffer.clear(); dropping = true;
                if (probing) { port->close(); probeTimer.start(0); return; }
                emit serialError("Входящая строка UART длиннее 512 байт");
                writeData("{\"type\":\"error\",\"code\":\"frame_too_long\",\"detail\":\"maximum frame length is 512 bytes\"}\n");
            }
        }
    }
}
