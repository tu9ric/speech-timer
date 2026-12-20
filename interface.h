#ifndef INTERFACE_H
#define INTERFACE_H
#include <QMainWindow>
#include <QJsonObject>
#include <QTimer>
#include <QTemporaryDir>
#include <memory>
#include "serial.h"
#include "logs.h"
#include "timerengine.h"
QT_BEGIN_NAMESPACE
namespace Ui { class Interface; }
QT_END_NAMESPACE
class QDialog;
class Interface : public QMainWindow {
    Q_OBJECT
public:
    explicit Interface(QWidget *parent = nullptr);
    ~Interface();
    void selectPort(const QString &portName);
    void autoConnectPort();
signals:
    void sendCOM(QString com);
    void sendBitrate(QString bitrate);
private slots:
    void loadAvailablePorts();
    void on_COMbut_clicked();
    void on_COM_Refresh_clicked();
    void on_Auto_select_clicked();
    void on_SetDuration_clicked();
    void on_StartPause_clicked();
    void on_Stop_clicked();
    void on_Open_Logs_clicked();
    void on_Drivers_clicked();
    void on_Fullscreen_clicked();
    void receiveLine(const QByteArray &line);
    void updateDisplay();
protected:
    void showEvent(QShowEvent *event) override;
    bool event(QEvent *event) override;
private:
    void applyNativeLightFrame();
    QString lastAccent;
    void applyLocal(const QJsonObject &command);
    bool dispatchCommand(const QJsonObject &command, QString *code, QString *detail);
    void sendMessage(const QJsonObject &message);
    void sendState();
    void beep(int count);
    Ui::Interface *ui;
    Serial *serial;
    Logs *logger;
    TimerEngine *timer;
    QTimer displayTimer;
    QTimer transmitTimer;
    QDialog *journalWindow = nullptr;
    bool compact = false;
    QTimer driverPoll;
    quintptr driverProcess = 0;
    std::unique_ptr<QTemporaryDir> driverDirectory;
};
#endif
