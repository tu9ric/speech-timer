#include <QtTest>
#include <QApplication>
#include <QDialog>
#include <QSettings>
#include <QTableWidget>
#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QFontMetricsF>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QTemporaryDir>
#include <QToolButton>
#include <QDir>
#include <QJsonDocument>
#include "interface.h"
#include "theme.h"
#include "timerbackground.h"

class AppearanceTests : public QObject {
    Q_OBJECT
private slots:
    void fixedLightPalette() {
        QCOMPARE(QApplication::style()->objectName(),QString("fusion"));
        QPalette dark=QApplication::palette();
        dark.setColor(QPalette::Window,QColor("#121212"));
        dark.setColor(QPalette::Base,QColor("#181818"));
        dark.setColor(QPalette::ButtonText,Qt::white);
        QApplication::setPalette(dark);
        QCoreApplication::processEvents();
        QCOMPARE(QApplication::palette().color(QPalette::Window),QColor(Qt::white));
        QCOMPARE(QApplication::palette().color(QPalette::Base),QColor(Qt::white));
        QCOMPARE(QApplication::palette().color(QPalette::ButtonText),QColor("#263b45"));
    }
    void layoutControlsAndAssets() {
        Interface window;
        window.resize(1120,780);
        window.show();
        QTest::qWait(50);
        QVERIFY(!window.findChild<QLabel*>("SchoolLogo")->pixmap().isNull());
        QVERIFY(QFontDatabase::families().contains("Inter"));
        QFile installer(":/timer/assets/stm_driver.exe");
        if (installer.exists()) {
        QVERIFY(installer.open(QIODevice::ReadOnly));
        QCOMPARE(installer.read(2),QByteArray("MZ"));
        for (const auto &name : {"silabser.inf","silabser.cat","x64/silabser.sys"}) {
            QFile driver(":/timer/assets/cp210x/" + QString(name));
            QVERIFY(driver.open(QIODevice::ReadOnly)); QVERIFY(driver.size()>1000);
        }
        } else {
            QVERIFY(!QFile::exists(":/timer/assets/cp210x/x64/silabser.sys"));
            QVERIFY(window.findChild<QPushButton*>("Drivers"));
        }
        auto *baud=window.findChild<QComboBox*>("Bitrate");
        QVERIFY(baud); QCOMPARE(baud->currentText(),QString::number(Serial::BaudRate));
        baud->setCurrentText("115200");
        QCOMPARE(window.findChild<Serial*>()->baudRate(),115200);
        QCOMPARE(QSettings().value("serial/baudRate").toInt(),115200);
        for (const auto rate : Serial::supportedBaudRates()) {
            baud->setCurrentText(QString::number(rate));
            QStyleOptionComboBox option; option.initFrom(baud);
            const auto field=baud->style()->subControlRect(QStyle::CC_ComboBox,&option,QStyle::SC_ComboBoxEditField,baud);
            QVERIFY2(field.width()>=QFontMetrics(baud->font()).horizontalAdvance(baud->currentText()),qPrintable(baud->currentText()));
        }
        baud->setCurrentText("57600");
        for(const QString &name:{"COM_Refresh","Auto_select","COMbut","SetDuration","StartPause","Stop","Open_Logs","Drivers"}){
            auto *button=window.findChild<QPushButton*>(name);
            QVERIFY2(button,qPrintable(name));
            QVERIFY2(button->height()>=40,qPrintable(name+" height"));
            QVERIFY2(button->width()>=QFontMetrics(button->font()).horizontalAdvance(button->text())+20,qPrintable(name+" text clipping"));
        }
        for(const QString &name:{"Minutes","Seconds"}){
            auto *spin=window.findChild<QSpinBox*>(name);
            QCOMPARE(spin->buttonSymbols(),QAbstractSpinBox::NoButtons);
            QVERIFY(spin->height()>=40);
        }
        QVERIFY(!window.findChild<QPushButton*>("Extend"));
        QVERIFY(!window.findChild<QPushButton*>("Reset"));
        QCOMPARE(window.findChild<QPushButton*>("Stop")->text(),QString::fromUtf8("Сбросить"));
        auto *engine=window.findChild<TimerEngine*>();
        QVERIFY(engine);
        QVERIFY(engine->apply({{"event","set_duration"},{"seconds",900}}));
        window.findChild<QPushButton*>("StartPause")->click();
        QCOMPARE(engine->snapshot()["status"].toString(),QString("running"));
        window.findChild<QPushButton*>("StartPause")->click();
        QCOMPARE(engine->snapshot()["status"].toString(),QString("paused"));
        const auto remaining=engine->snapshot()["remaining_ms"].toInteger();
        QVERIFY(QMetaObject::invokeMethod(&window,"receiveLine",Qt::DirectConnection,Q_ARG(QByteArray,QByteArray("{\"event\":\"extend\",\"seconds\":60}"))));
        QCOMPARE(engine->snapshot()["remaining_ms"].toInteger(),remaining+60000);
        QVERIFY(QMetaObject::invokeMethod(&window,"receiveLine",Qt::DirectConnection,Q_ARG(QByteArray,QByteArray("{\"event\":\"reset\"}"))));
        QCOMPARE(engine->snapshot()["remaining_ms"].toInteger(),qint64(900000));
        auto *toggle=window.findChild<QToolButton*>("DiagnosticsToggle");
        toggle->click();QVERIFY(window.findChild<QWidget*>("Diagnostics")->isVisible());
        toggle->click();QVERIFY(!window.findChild<QWidget*>("Diagnostics")->isVisible());
        auto *display=window.findChild<QLabel*>("TimerDisplay");
        QVERIFY(QFontMetrics(display->font()).horizontalAdvance(display->text())<=display->width());
        QVERIFY(display->font().pixelSize()>100);
        window.resize(960,660);QTest::qWait(30);
        for(const auto *button:window.findChildren<QPushButton*>()){
            const QPoint position=button->mapTo(&window,QPoint(0,0));
            QVERIFY2(position.x()>=0 && position.x()+button->width()<=window.width(),qPrintable(button->objectName()));
        }
    }
    void stopAndRemoteFullscreen() {
        Interface window;window.resize(1120,780);window.show();QCoreApplication::processEvents();
        auto *engine=window.findChild<TimerEngine*>();
        QVERIFY(engine->apply({{"event","set_duration"},{"seconds",900}}));
        window.findChild<QPushButton*>("Stop")->click();
        QCOMPARE(engine->snapshot()["status"].toString(),"idle");
        QVERIFY(!window.findChild<QPushButton*>("StartPause")->isEnabled());
        auto remote=[&](const QByteArray &bytes){QVERIFY(QMetaObject::invokeMethod(&window,"receiveLine",Qt::DirectConnection,Q_ARG(QByteArray,bytes)));};
        const auto version=engine->snapshot()["version"].toInteger();
        remote("{\"event\":\"fullscreen\",\"seconds\":1}");QVERIFY(!window.isFullScreen());
        remote("{\"event\":\"fullscreen\"}");QVERIFY(window.isFullScreen());
        for (auto *button : window.findChildren<QAbstractButton*>()) QVERIFY2(!button->isVisible(),qPrintable(button->objectName()));
        remote("{\"event\":\"fullscreen\"}");QVERIFY(!window.isFullScreen());
        QVERIFY(window.findChild<QWidget*>("Controls")->isVisible());
        remote("{\"event\":\"fullscreen\",\"extra\":true}");QVERIFY(!window.isFullScreen());
        remote("{\"event\":\"fullscreen\"}");QVERIFY(window.isFullScreen());
        for (auto *button : window.findChildren<QAbstractButton*>()) QVERIFY2(!button->isVisible(),qPrintable(button->objectName()));
        QCOMPARE(engine->snapshot()["version"].toInteger(),version);
        QCOMPARE(engine->snapshot()["status"].toString(),"idle");
        QMetaObject::invokeMethod(&window,"on_Fullscreen_clicked",Qt::DirectConnection);
    }
    void journalWindow() {
        Interface window; window.show(); QCoreApplication::processEvents();
        window.findChild<QPushButton*>("Open_Logs")->click();
        auto *journal=window.findChild<QDialog*>("SpeechJournal");
        QVERIFY(journal); QVERIFY(journal->isVisible());
        auto *table=journal->findChild<QTableWidget*>("SpeechTable");
        QVERIFY(table); QCOMPARE(table->columnCount(),4);
        const auto output=qEnvironmentVariable("TIMER_RENDER_DIR");
        if (!output.isEmpty()) { QDir().mkpath(output); QCoreApplication::processEvents(); QVERIFY(journal->grab().save(output+"/journal.png")); }
        QMetaObject::invokeMethod(&window,"on_Fullscreen_clicked",Qt::DirectConnection);
        QVERIFY(!journal->isVisible());
        for (auto *button : window.findChildren<QAbstractButton*>()) QVERIFY2(!button->isVisible(),qPrintable(button->objectName()));
        QMetaObject::invokeMethod(&window,"on_Fullscreen_clicked",Qt::DirectConnection);
        QVERIFY(window.findChild<QPushButton*>("Open_Logs")->isVisible());
    }
    void zeroIsVisibleBeforeOvertimeSecond() {
        Interface window;window.show();
        auto *engine=window.findChild<TimerEngine*>();
        QVERIFY(engine->apply({{"event","set_duration"},{"seconds",1}}));
        QVERIFY(engine->apply({{"event","start"}}));
        QTRY_COMPARE(engine->snapshot()["status"].toString(),QString("expired"));
        auto *display=window.findChild<QLabel*>("TimerDisplay");
        QMetaObject::invokeMethod(&window,"updateDisplay",Qt::DirectConnection);
        QCOMPARE(display->text(),QString("00:00"));
        QTRY_COMPARE(display->text(),QString::fromUtf8("−00:01"));
        auto *pause = window.findChild<QPushButton*>("StartPause");
        QCOMPARE(pause->text(),QString::fromUtf8("Пауза"));
        QVERIFY(pause->isVisible()); QVERIFY(pause->isEnabled());
        pause->click();
        QCOMPARE(engine->snapshot()["status"].toString(),"paused");
        const auto remaining=engine->snapshot()["remaining_ms"].toInteger();
        QVERIFY(remaining < 0);
        QTest::qWait(150);
        QCOMPARE(engine->snapshot()["remaining_ms"].toInteger(),remaining);
        QCOMPARE(pause->text(),QString::fromUtf8("Продолжить"));
        pause->click();
        QCOMPARE(engine->snapshot()["status"].toString(),"expired");
        QCOMPARE(pause->text(),QString::fromUtf8("Пауза"));
    }
    void renderStates() {
        const QString output=qEnvironmentVariable("TIMER_RENDER_DIR");
        if(output.isEmpty())QSKIP("Set TIMER_RENDER_DIR to render visual QA artifacts");
        QDir().mkpath(output);
        Interface window;window.resize(1120,780);window.show();QTest::qWait(40);
        auto *engine=window.findChild<TimerEngine*>();
        auto capture=[&](const QString &name){
            QMetaObject::invokeMethod(&window,"updateDisplay",Qt::DirectConnection);
            QCoreApplication::processEvents();
            QImage image(window.size(),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);
            window.render(&image);
            QVERIFY(image.save(output+"/"+name+".png"));
        };
        QVERIFY(engine->apply({{"event","set_duration"},{"seconds",900}}));capture("ready");
        QVERIFY(engine->apply({{"event","start"}}));capture("running");
        QVERIFY(engine->apply({{"event","pause"}}));capture("paused");
        QVERIFY(engine->apply({{"event","set_duration"},{"seconds",240}}));
        QVERIFY(engine->apply({{"event","start"}}));capture("under-five");
        QCOMPARE(static_cast<TimerBackground*>(window.centralWidget())->accentColor(),QColor("#aa8617"));
        QVERIFY(engine->apply({{"event","set_duration"},{"seconds",60}}));
        QVERIFY(engine->apply({{"event","start"}}));capture("last-minute");
        QCOMPARE(static_cast<TimerBackground*>(window.centralWidget())->accentColor(),QColor("#d06528"));
        QVERIFY(engine->apply({{"event","set_duration"},{"seconds",1}}));
        QVERIFY(engine->apply({{"event","start"}}));QTest::qWait(1150);capture("overtime");
        QCOMPARE(static_cast<TimerBackground*>(window.centralWidget())->accentColor(),QColor("#cc3e42"));
        window.findChild<QToolButton*>("Fullscreen")->click();QTest::qWait(30);capture("display");
        QVERIFY(!window.findChild<QWidget*>("Controls")->isVisible());
        window.findChild<QToolButton*>("Fullscreen")->click();
    }
};
int main(int argc,char **argv){
    QApplication app(argc,argv);
    QCoreApplication::setOrganizationName("ISHITR");
    QCoreApplication::setApplicationName("SpeechTimerAppearanceTests");
    QSettings().remove("serial/baudRate");
    TimerTheme::apply(app);
    AppearanceTests tests;
    return QTest::qExec(&tests,argc,argv);
}
#include "appearance_tests.moc"
