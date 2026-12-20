#include <QMessageBox>
#include <QFile>
#include "interface.h"
#include "timerformat.h"
#include "portselection.h"
#include "ui_interface.h"
#include "v.h"
#include <QApplication>
#include <QDialog>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QPushButton>
#include <QAbstractSpinBox>
#include <QDesktopServices>
#include <QDir>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMap>
#include <QFile>
#include <QFileInfo>
#include <QStyle>
#include <QFontMetricsF>
#include <QShowEvent>
#include <QWindow>
#include <QMessageBox>
#include <QSaveFile>
#include <QSignalBlocker>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#endif
#include <QSerialPortInfo>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>
#include <QUrl>

Interface::Interface(QWidget *parent) : QMainWindow(parent), ui(new Ui::Interface) {
    ui->setupUi(this);
    QFile appearance(":/timer/assets/app.qss");
    if (appearance.open(QIODevice::ReadOnly)) setStyleSheet(QString::fromUtf8(appearance.readAll()));
    QPixmap school(":/timer/assets/school-logo.png");
    school=school.scaled(632,96,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    school.setDevicePixelRatio(2);
    ui->SchoolLogo->setPixmap(school);
    ui->SchoolLogo->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    ui->COM_Refresh->setIcon(QIcon(":/timer/assets/refresh.svg"));
    ui->COM_Refresh->setIconSize(QSize(20,20));
    ui->Diagnostics->hide();
    connect(ui->DiagnosticsToggle,&QToolButton::toggled,ui->Diagnostics,&QWidget::setVisible);
    ui->COM->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    ui->COM->setMinimumContentsLength(12);
    QFont statusFont("Inter");statusFont.setPixelSize(11);statusFont.setWeight(QFont::DemiBold);
    statusFont.setLetterSpacing(QFont::AbsoluteSpacing,1.1);
    ui->TimerStatus->setFont(statusFont);
    setWindowIcon(QIcon(":/timer/timer.svg"));
    setWindowTitle("Таймер выступлений — ИШИТР ТПУ");
    serial = new Serial(this);
    logger = new Logs(this);
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(folder);
    timer = new TimerEngine(this, {}, folder + "/timer.ini");
    ui->statusbar->addWidget(ui->Connection);
    ui->statusbar->addPermanentWidget(ui->version);
    ui->version->setText(QString("v1.1.%1 · UART 57600 8N1").arg(BUILD_NUMBER));
    connect(this, &Interface::sendCOM, serial, &Serial::writeCOM);
    connect(this, &Interface::sendBitrate, serial, &Serial::writeBitrate);
    connect(ui->Bitrate, &QComboBox::currentTextChanged, this, [this](const QString &baud) { emit sendBitrate(baud); });
    connect(serial, &Serial::bitrateChanged, this, [this](int baud) {
        const QSignalBlocker blocked(ui->Bitrate);
        ui->Bitrate->setCurrentText(QString::number(baud));
        QSettings().setValue("serial/baudRate", baud);
        ui->version->setText(QString("v1.1.%1 · UART %2 8N1").arg(BUILD_NUMBER).arg(baud));
        transmitTimer.setInterval(qMax(500, 5000000/baud));
    });
    connect(serial, &Serial::lineReceived, this, &Interface::receiveLine);
    connect(serial, &Serial::connectionStatusChanged, this, [this](bool connected) {
        ui->Connection->setText(connected ? "● COM подключён" : "○ COM отключён");
        ui->COMbut->setProperty("connected",connected);
        ui->COMbut->style()->unpolish(ui->COMbut);ui->COMbut->style()->polish(ui->COMbut);
        ui->COMbut->setText(connected ? "Отключить" : "Подключить");
        ui->Connection->setStyleSheet(connected ? "color:#43816b" : "color:#89959d");
        if (connected) sendState();
    });
    connect(serial, &Serial::probePortChanged, this, [this](const QString &name) {
        ui->statusbar->showMessage("Проверка таймера: " + name + "…");
    });
    connect(serial, &Serial::autoConnectionFinished, this, [this](const QString &name) {
        if (name.isEmpty()) {
            ui->statusbar->showMessage("Таймер не найден: ни один COM-порт не ответил Timer.", 6000);
            return;
        }
        int index = ui->COM->findData(name);
        if (index < 0) { ui->COM->addItem(name,name); index = ui->COM->count()-1; }
        ui->COM->setCurrentIndex(index);
        QSettings().setValue("serial/lastPort", name);
        ui->statusbar->showMessage("Таймер найден: " + name, 5000);
    });
    connect(serial, &Serial::serialError, this, [this](const QString &message) {
        ui->statusbar->showMessage(message, 6000);
    });
    connect(serial, &Serial::activityTimedOut, this, [this] {
        ui->statusbar->showMessage("Нет входящих данных от МК более 3 секунд", 5000);
    });
    connect(serial, &Serial::dataRecivied, this, [this](const QByteArray &line) { ui->RX->setText("RX: " + QString::fromUtf8(line).left(90)); });
    connect(serial, &Serial::dataTransmitted, this, [this](const QByteArray &line) { ui->TX->setText("TX: " + QString::fromUtf8(line).left(90)); });
    connect(timer, &TimerEngine::stateChanged, this, &Interface::updateDisplay);
    connect(timer, &TimerEngine::warning, this, [this](int seconds) {
        sendMessage({{"type", "warning"}, {"seconds_before_end", seconds}});
        beep(2);
    });
    connect(timer, &TimerEngine::expired, this, [this] {
        sendMessage({{"type", "expired"}});
        beep(3);
    });
    connect(logger, &Logs::logError, this, [this](const QString &error) { ui->statusbar->showMessage(error, 6000); });
    displayTimer.setInterval(100);
    connect(&displayTimer, &QTimer::timeout, this, [this] { logger->observe(timer->snapshot()); updateDisplay(); });
    displayTimer.start();
    transmitTimer.setInterval(500);
    connect(&transmitTimer, &QTimer::timeout, this, &Interface::sendState);
    transmitTimer.start();
    auto shortcut = [this](const QKeySequence &keys, auto action) {
        auto *key = new QShortcut(keys, this);
        connect(key, &QShortcut::activated, this, [action] { if (!qobject_cast<QAbstractSpinBox *>(QApplication::focusWidget())) action(); });
    };
    shortcut(QKeySequence(Qt::Key_Space), [this] { on_StartPause_clicked(); });
    shortcut(QKeySequence(Qt::Key_Plus), [this] { applyLocal({{"event", "extend"}, {"seconds", 60}}); });
    shortcut(QKeySequence(Qt::Key_R), [this] { applyLocal({{"event", "reset"}}); });
    auto *fullscreenKey = new QShortcut(QKeySequence(Qt::Key_F11), this);
    connect(fullscreenKey, &QShortcut::activated, this, &Interface::on_Fullscreen_clicked);
    auto *escapeKey=new QShortcut(QKeySequence(Qt::Key_Escape),this);
    connect(escapeKey,&QShortcut::activated,this,[this]{if(compact)on_Fullscreen_clicked();});
    const int baud = QSettings().value("serial/baudRate", Serial::BaudRate).toInt();
    serial->writeBitrate(QString::number(Serial::supportedBaudRates().contains(baud) ? baud : Serial::BaudRate));
    loadAvailablePorts();
    logger->observe(timer->snapshot());
    updateDisplay();
}
Interface::~Interface() {
    logger->observe(timer->snapshot());
    logger->finish();
#ifdef Q_OS_WIN
    if(driverProcess) {
        CloseHandle(reinterpret_cast<HANDLE>(driverProcess));
        if(driverDirectory)driverDirectory->setAutoRemove(false);
    }
#endif
    delete ui;
}
void Interface::loadAvailablePorts() {
    const QString old = ui->COM->currentData().toString();
    ui->COM->clear();
    QString cp210xDefault;
    for (const auto &info : QSerialPortInfo::availablePorts()) {
        const QString label = info.description().isEmpty() ? info.portName() : info.portName() + " — " + info.description();
        ui->COM->addItem(label, info.portName());
        if (cp210xDefault.isEmpty() && isCp210xPort(info.description(), info.manufacturer(), info.hasVendorIdentifier() ? info.vendorIdentifier() : 0))
            cp210xDefault = info.portName();
    }
    const int previous = ui->COM->findData(old);
    if (previous >= 0) ui->COM->setCurrentIndex(previous);
    else if (!cp210xDefault.isEmpty()) ui->COM->setCurrentIndex(ui->COM->findData(cp210xDefault));
}
void Interface::selectPort(const QString &name) {
    int index = ui->COM->findData(name);
    if (index < 0) { ui->COM->addItem(name, name); index = ui->COM->count()-1; }
    ui->COM->setCurrentIndex(index);
    QSettings().setValue("serial/lastPort", name);
    emit sendCOM(name);
}
void Interface::on_COMbut_clicked() {
    if (serial->isOpen()) { serial->disconnectPort(); return; }
    const QString name = ui->COM->currentData().toString();
    if (name.isEmpty()) { ui->statusbar->showMessage("Выберите COM-порт после подключения платы", 5000); return; }
    selectPort(name);
}
void Interface::on_COM_Refresh_clicked() { loadAvailablePorts(); }
void Interface::on_Auto_select_clicked() { autoConnectPort(); }
void Interface::autoConnectPort() {
    loadAvailablePorts();
    QList<TimerPortCandidate> candidates;
    for (const auto &info : QSerialPortInfo::availablePorts()) {
        const QString description = info.description() + " " + info.manufacturer();
        const bool stm = description.contains("STM", Qt::CaseInsensitive)
            || description.contains("ST-Link", Qt::CaseInsensitive)
            || (info.hasVendorIdentifier() && info.vendorIdentifier() == 0x0483);
        const bool cp210x = isCp210xPort(info.description(), info.manufacturer(), info.hasVendorIdentifier() ? info.vendorIdentifier() : 0);
        candidates.append({info.portName(), stm, info.hasVendorIdentifier(), cp210x});
    }
    serial->probePorts(timerProbePorts(candidates, QSettings().value("serial/lastPort").toString()));
}
void Interface::sendMessage(const QJsonObject &message) {
    if (serial->isOpen()) serial->writeData(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)) + '\n');
}
void Interface::sendState() { sendMessage({{"type", "state"}, {"data", timer->snapshot()}}); }
void Interface::receiveLine(const QByteArray &line) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        sendMessage({{"type", "error"}, {"code", "invalid_json"}, {"detail", "expected JSON object"}}); return;
    }
    QString code, detail;
    if (dispatchCommand(document.object(), &code, &detail)) {
        sendState(); transmitTimer.start();
    } else sendMessage({{"type", "error"}, {"code", code}, {"detail", detail}});
}
void Interface::applyLocal(const QJsonObject &command) {
    QString code, detail;
    if (!dispatchCommand(command, &code, &detail)) ui->statusbar->showMessage("Команда недоступна в текущем состоянии", 4000);
    else { sendState(); transmitTimer.start(); }
}
void Interface::on_SetDuration_clicked() {
    const int seconds = ui->Minutes->value()*60 + ui->Seconds->value();
    if (seconds < 1 || seconds > TimerEngine::MaxSeconds) { ui->statusbar->showMessage("Длительность: от 1 секунды до 24 часов", 5000); return; }
    applyLocal({{"event", "set_duration"}, {"seconds", seconds}});
}
void Interface::on_StartPause_clicked() {
    const QString status = timer->snapshot().value("status").toString();
    if (status == "idle") { ui->statusbar->showMessage("Сначала задайте длительность выступления", 4000); return; }
    applyLocal({{"event", "start_pause"}});
}
void Interface::on_Stop_clicked() { applyLocal({{"event", "stop"}}); }
bool Interface::dispatchCommand(const QJsonObject &command, QString *code, QString *detail) {
    if (command.value("event").toString() == "fullscreen") {
        if (command.size() != 1) {
            if (code) *code = "invalid_command";
            if (detail) *detail = "fullscreen accepts no additional fields";
            return false;
        }
        on_Fullscreen_clicked();
        return true;
    }
    const auto before = timer->snapshot();
    const bool accepted = timer->apply(command, code, detail);
    if (accepted) { logger->observe(before); logger->observe(timer->snapshot()); }
    return accepted;
}
void Interface::on_Open_Logs_clicked() {
    if (compact) return;
    if (journalWindow) { journalWindow->show(); journalWindow->raise(); journalWindow->activateWindow(); return; }
    journalWindow = new QDialog(this);
    journalWindow->setObjectName("SpeechJournal");
    journalWindow->setWindowTitle("Журнал выступлений");
    journalWindow->resize(850, 480);
    auto *layout = new QVBoxLayout(journalWindow);
    layout->setContentsMargins(24,24,24,24); layout->setSpacing(16);
    auto *title = new QLabel("Выступления дольше 30 секунд", journalWindow);
    title->setStyleSheet("font-size:20px; font-weight:600;"); layout->addWidget(title);
    auto *note = new QLabel("Паузы не учитываются. Текущее выступление обновляется автоматически.", journalWindow);
    note->setWordWrap(true); layout->addWidget(note);
    auto *table = new QTableWidget(journalWindow);
    table->setObjectName("SpeechTable"); table->setColumnCount(Logs::headers().size());
    table->setHorizontalHeaderLabels(Logs::headers());
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true); table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(table);
    auto refresh = [this, table] {
        const auto rows = logger->rows(); table->setRowCount(rows.size());
        for (int i=0; i<rows.size(); ++i) for (int j=0; j<rows[i].size(); ++j)
            table->setItem(i,j,new QTableWidgetItem(rows[i][j]));
    };
    connect(logger,&Logs::recordsChanged,journalWindow,refresh); refresh();
    auto *buttons = new QHBoxLayout;
    auto *exportButton = new QPushButton("Сохранить CSV…",journalWindow);
    auto *folderButton = new QPushButton("Открыть папку",journalWindow);
    auto *closeButton = new QPushButton("Закрыть",journalWindow);
    buttons->addWidget(exportButton); buttons->addWidget(folderButton); buttons->addStretch(); buttons->addWidget(closeButton);
    layout->addLayout(buttons);
    connect(exportButton,&QPushButton::clicked,journalWindow,[this] {
        const auto path = QFileDialog::getSaveFileName(journalWindow,"Сохранить журнал",QDir::homePath()+"/speeches.csv","CSV (*.csv)");
        if (!path.isEmpty() && !logger->exportCsv(path)) QMessageBox::warning(journalWindow,"Журнал","Не удалось сохранить CSV. Проверьте путь и закройте файл в Excel.");
    });
    connect(folderButton,&QPushButton::clicked,journalWindow,[this] { QDesktopServices::openUrl(QUrl::fromLocalFile(logger->directory())); });
    connect(closeButton,&QPushButton::clicked,journalWindow,&QDialog::hide);
    journalWindow->show();
}
void Interface::on_Fullscreen_clicked() {
    compact = !compact;
    if (compact && journalWindow) journalWindow->hide();
    ui->Fullscreen->setVisible(!compact);
    ui->ComPanel->setVisible(!compact); ui->Controls->setVisible(!compact);
    ui->Footer->setVisible(!compact);
    ui->Diagnostics->setVisible(!compact && ui->DiagnosticsToggle->isChecked());
    ui->statusbar->setVisible(!compact);
    ui->Fullscreen->setText(compact ? "Вернуться · F11" : "Экран для зала · F11");
    if (compact) showFullScreen(); else showNormal();
}
void Interface::beep(int count) {
    if (!ui->Sound->isChecked()) return;
    for (int i = 0; i < count; ++i) QTimer::singleShot(i*350, this, [] { QApplication::beep(); });
}
void Interface::updateDisplay() {
    const QJsonObject state = timer->snapshot();
    const QString status = state.value("status").toString();
    const QString phase = state.value("phase").toString();
    const qint64 ms = state.value("remaining_ms").toInteger();
    const QString text = formatTimerTime(ms);
    ui->TimerDisplay->setText(text);
    QFont font("Inter");font.setWeight(QFont::Bold);font.setPixelSize(260);
    QFontMetricsF metrics(font);
    const double ratio=qMin((ui->TimerDisplay->width()-24)/qMax(1.0,metrics.horizontalAdvance(text)),
                             (ui->TimerDisplay->height()-12)/qMax(1.0,metrics.height()));
    font.setPixelSize(qBound(32,int(260*ratio),300));
    if(ui->TimerDisplay->font()!=font)ui->TimerDisplay->setFont(font);
    QString color = "#1c292f";
    if (status == "idle" || status == "paused") color = "#a4afb6";
    else if (status == "ready") color = "#397e94";
    else if (phase == "under_five_minutes") color = "#aa8617";
    else if (phase == "last_minute") color = "#d06528";
    else if (phase == "overtime") color = "#cc3e42";
    const QString digitStyle=QString("color:%1; font-family:'Inter'; font-size:%2px; font-weight:700;").arg(color).arg(font.pixelSize());
    if(ui->TimerDisplay->styleSheet()!=digitStyle)ui->TimerDisplay->setStyleSheet(digitStyle);
    QString accent="#397e94";
    if(phase=="under_five_minutes")accent="#aa8617";
    else if(phase=="last_minute")accent="#d06528";
    else if(phase=="overtime")accent="#cc3e42";
    else if(status=="paused")accent="#a4afb6";
    if(lastAccent!=accent){
        lastAccent=accent;
        ui->centralwidget->setAccent(QColor(accent));
        ui->Progress->setStyleSheet("QProgressBar::chunk { background:"+accent+"; border-radius:3px; }");
        ui->TimerStatus->setStyleSheet("color:"+accent+";");
    }
    const QMap<QString, QString> labels{{"waiting","Ожидание"},{"ready","Установка времени"},{"running","Идёт выступление"},{"paused","Пауза"},{"under_five_minutes","Осталось меньше 5 минут"},{"last_minute","Последняя минута"},{"overtime","Время вышло"}};
    QString label=labels.value(phase).toUpper();
    if(status=="running")label="●  "+label;
    else if(status=="paused")label="Ⅱ  "+label;
    ui->TimerStatus->setText(label);
    ui->StartPause->setText((status == "running" || status == "expired") ? "Пауза" : status == "paused" ? "Продолжить" : "Начать");
    ui->StartPause->setEnabled(status != "idle");
    const qint64 duration = state.value("duration_ms").toInteger();
    ui->Progress->setValue(duration > 0 ? int(qBound(qint64(0), ms*1000/duration, qint64(1000))) : 0);
}

void Interface::applyNativeLightFrame(){
#ifdef Q_OS_WIN
    if(!windowHandle())return;
    const HWND handle=reinterpret_cast<HWND>(winId());
    const BOOL dark=FALSE;
    DwmSetWindowAttribute(handle,20,&dark,sizeof(dark));
    const COLORREF caption=RGB(255,255,255),text=RGB(38,59,69),border=RGB(226,233,238);
    DwmSetWindowAttribute(handle,35,&caption,sizeof(caption));
    DwmSetWindowAttribute(handle,36,&text,sizeof(text));
    DwmSetWindowAttribute(handle,34,&border,sizeof(border));
#endif
}
void Interface::showEvent(QShowEvent *event){ QMainWindow::showEvent(event);applyNativeLightFrame(); }
bool Interface::event(QEvent *event){
    const bool result=QMainWindow::event(event);
    if(event->type()==QEvent::ThemeChange && isVisible())applyNativeLightFrame();
    return result;
}

void Interface::on_Drivers_clicked() {
    if (!QFile::exists(":/timer/assets/stm_driver.exe")) { QMessageBox::information(this, tr("Драйверы"), tr("Установите драйверы STM32 и CP210x с сайтов производителей.")); return; }
#ifndef Q_OS_WIN
    QMessageBox::information(this,"Драйвер STM32","Встроенный установщик предназначен для Windows.");
#else
    if(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"wine_get_version")) {
        QMessageBox::information(this,"Драйвер STM32","Устанавливайте драйвер в настоящей Windows. Wine не устанавливает аппаратные драйверы STM32.");
        return;
    }
    if(driverProcess)return;
    driverDirectory=std::make_unique<QTemporaryDir>(QDir::tempPath()+"/SpeechTimer-driver-XXXXXX");
    if(!driverDirectory->isValid()) { driverDirectory.reset(); return; }
    const QStringList files{"stm_driver.exe", "cp210x/silabser.inf", "cp210x/silabser.cat", "cp210x/x64/silabser.sys", "install-drivers.cmd"};
    for (const auto &name : files) {
        QFile resource(":/timer/assets/" + name);
        const QString path=driverDirectory->filePath(name);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile target(path);
        if (!resource.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this,"Драйверы","Не удалось извлечь пакет драйверов."); driverDirectory.reset(); return;
        }
        const auto bytes=resource.readAll();
        if(!target.open(QIODevice::WriteOnly) || target.write(bytes)!=bytes.size() || !target.commit()) {
            QMessageBox::warning(this,"Драйверы","Не удалось сохранить пакет драйверов."); driverDirectory.reset(); return;
        }
    }
    // Use the system directory rather than relying on PATH or the Windows drive letter.
    wchar_t systemDirectory[MAX_PATH]{};
    if (!GetSystemDirectoryW(systemDirectory,MAX_PATH)) { driverDirectory.reset(); return; }
    const std::wstring command=std::wstring(systemDirectory)+L"\\cmd.exe";
    const std::wstring parameters=("/d /s /c \"\"" + QDir::toNativeSeparators(driverDirectory->filePath("install-drivers.cmd")) + "\"\"").toStdWString();
    const std::wstring directory=QDir::toNativeSeparators(driverDirectory->path()).toStdWString();
    SHELLEXECUTEINFOW info{};info.cbSize=sizeof(info);
    info.fMask=SEE_MASK_NOCLOSEPROCESS;info.hwnd=reinterpret_cast<HWND>(winId());
    info.lpVerb=L"runas";info.lpFile=command.c_str();info.lpParameters=parameters.c_str();info.lpDirectory=directory.c_str();info.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&info)) {
        const DWORD error=GetLastError();
        if(error==ERROR_CANCELLED)ui->statusbar->showMessage("Установка отменена пользователем",5000);
        else QMessageBox::warning(this,"Драйвер STM32",QString("Не удалось запустить установщик. Код Windows: %1").arg(error));
        driverDirectory.reset();return;
    }
    driverProcess=reinterpret_cast<quintptr>(info.hProcess);
    ui->Drivers->setEnabled(false);ui->Drivers->setText("Установка…");
    driverPoll.setInterval(500);
    driverPoll.disconnect(this);
    connect(&driverPoll,&QTimer::timeout,this,[this]{
        DWORD result=0;
        if(!GetExitCodeProcess(reinterpret_cast<HANDLE>(driverProcess),&result)) {
            result=GetLastError();
        } else if(result==STILL_ACTIVE)return;
        driverPoll.stop();CloseHandle(reinterpret_cast<HANDLE>(driverProcess));driverProcess=0;
        QFile results(driverDirectory->filePath("driver-results.txt"));
        QString summary;
        if (results.open(QIODevice::ReadOnly)) summary=QString::fromUtf8(results.readAll());
        results.close();
        if (summary.isEmpty() && result==0) result=1;
        driverDirectory.reset();ui->Drivers->setEnabled(true);ui->Drivers->setText("Установить драйвер");
        loadAvailablePorts();
        if(result==0 || result==3010)QMessageBox::information(this,"Драйвер STM32",result==3010 ? "Установщик завершён. Windows требуется перезагрузка." : "Оба установщика завершены. Подключите плату и нажмите «Авто».");
        else QMessageBox::warning(this,"Драйвер STM32",QString("Установка завершилась с ошибкой %1.\n%2").arg(result).arg(summary));
    });
    driverPoll.start();
#endif
}
