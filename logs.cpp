#include "logs.h"
#include "timerformat.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <utility>

Logs::Logs(QObject *parent, const QString &directory, std::function<qint64()> clock)
    : QObject(parent), m_directory(directory), m_clock(std::move(clock)) {
    m_elapsed.start();
    if (m_directory.isEmpty()) m_directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/logs";
    QDir().mkpath(m_directory);
    QFile file(csvPath());
    if (file.open(QIODevice::ReadOnly)) {
        QString text = QString::fromUtf8(file.readAll());
        if (text.startsWith(QChar(0xfeff))) text.remove(0, 1);
        const auto lines = text.split('\n', Qt::SkipEmptyParts);
        const bool legacySeconds = lines.value(0).contains("Длительность, сек");
        for (int i = 1; i < lines.size(); ++i) {
            QString line = lines[i]; if (line.endsWith('\r')) line.chop(1);
            auto fields = line.split(';');
            bool ok = false; const int number = fields.value(0).toInt(&ok);
            if (ok && number > 0 && fields.size() == headers().size()) {
                if (legacySeconds) {
                    bool valid = false; const auto seconds = fields[2].toLongLong(&valid);
                    if (valid && seconds >= 0) fields[2] = QString("%1:%2").arg(seconds / 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
                }
                m_rows.append(fields); m_nextNumber = qMax(m_nextNumber, number + 1);
            }
        }
        file.close();
        if (legacySeconds) writeCsv(csvPath());
    }
}
QString Logs::csvPath() const { return m_directory + "/speeches.csv"; }
QStringList Logs::headers() { return {"Номер выступления", "Оставшееся время", "Длительность (мм:сс)", "Начало выступления"}; }
qint64 Logs::now() const { return m_clock ? m_clock() : m_elapsed.elapsed(); }
QByteArray Logs::csv() const {
    QByteArray result("\xEF\xBB\xBF");
    result += headers().join(';').toUtf8() + "\r\n";
    for (const auto &row : m_rows) result += row.join(';').toUtf8() + "\r\n";
    return result;
}
bool Logs::writeCsv(const QString &path) {
    QSaveFile file(path);
    const auto bytes = csv();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        emit logError("Не удалось записать CSV: " + file.errorString()); return false;
    }
    return true;
}
bool Logs::exportCsv(const QString &path) { return writeCsv(path); }
void Logs::saveRecord() {
    if (!m_session || m_activeMs <= 30000) return;
    const QStringList row{QString::number(m_row < 0 ? m_nextNumber++ : m_rows[m_row][0].toInt()),
                          formatTimerTime(m_remainingMs), formatTimerTime((m_activeMs / 1000) * 1000), m_started};
    if (m_row < 0) { m_row = m_rows.size(); m_rows.append(row); }
    else m_rows[m_row] = row;
    writeCsv(csvPath());
    m_lastSavedSecond = m_activeMs / 1000;
    emit recordsChanged();
}
void Logs::observe(const QJsonObject &state) {
    const auto time = now();
    if (m_session && m_running) m_activeMs += qMax(qint64(0), time - m_lastTime);
    m_lastTime = time;
    const QString status = state.value("status").toString();
    const bool running = status == "running" || status == "expired";
    const bool ongoing = running || status == "paused";
    if (m_session && !ongoing) finish(); // Keep the last pre-reset remaining time.
    if (!m_session && running) {
        m_session = true; m_activeMs = 0; m_row = -1; m_lastSavedSecond = -1;
        m_started = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    }
    m_running = running;
    if (m_session) {
        const auto previousRemaining = m_remainingMs;
        m_remainingMs = state.value("remaining_ms").toInteger();
        if (m_activeMs > 30000 && (m_activeMs / 1000 != m_lastSavedSecond || (!running && previousRemaining != m_remainingMs))) saveRecord();
    }
}
void Logs::finish() {
    saveRecord();
    m_session = m_running = false;
    m_row = -1;
}
