#include "timerengine.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <cmath>
#include <utility>
#include <QStringList>

TimerEngine::TimerEngine(QObject *parent, std::function<qint64()> clock, const QString &settingsFile)
    : QObject(parent), m_clock(std::move(clock)), m_settingsFile(settingsFile) {
    restore();
    m_tick.setInterval(100);
    m_tick.setTimerType(Qt::PreciseTimer);
    connect(&m_tick, &QTimer::timeout, this, &TimerEngine::tick);
    m_tick.start();
}
qint64 TimerEngine::now() const { return m_clock ? m_clock() : QDateTime::currentMSecsSinceEpoch(); }
qint64 TimerEngine::remaining() const {
    return (m_status == "running" || m_status == "expired") ? m_deadline - now() : m_remaining;
}
QString TimerEngine::phase(qint64 ms) const {
    if (m_status == "idle") return "waiting";
    if (m_status == "ready" || m_status == "paused") return m_status;
    if (m_status == "expired" || ms <= 0) return "overtime";
    if (ms <= 60000) return "last_minute";
    if (ms <= 300000) return "under_five_minutes";
    return "running";
}
QJsonObject TimerEngine::snapshot() const {
    const qint64 time = now();
    const qint64 ms = (m_status == "running" || m_status == "expired") ? m_deadline - time : m_remaining;
    QJsonArray fired;
    for (int threshold : {300, 120, 60}) if (m_fired.contains(threshold)) fired.append(threshold);
    return {{"status", m_status}, {"phase", phase(ms)}, {"duration_ms", m_duration},
            {"remaining_ms", ms}, {"deadline_utc_ms", (m_status == "running" || m_status == "expired") ? QJsonValue(m_deadline) : QJsonValue(QJsonValue::Null)},
            {"server_time_utc_ms", time}, {"version", m_version}, {"warnings_fired_seconds", fired}};
}
void TimerEngine::commit() {
    ++m_version;
    if (!m_settingsFile.isEmpty()) {
        QSettings settings(m_settingsFile, QSettings::IniFormat);
        settings.setValue("timer/state", QJsonDocument(snapshot()).toJson(QJsonDocument::Compact));
        settings.setValue("timer/expiredNotified", m_expiredNotified);
        settings.sync();
    }
    emit stateChanged();
}
void TimerEngine::restore() {
    if (m_settingsFile.isEmpty()) return;
    QSettings settings(m_settingsFile, QSettings::IniFormat);
    const QJsonObject s = QJsonDocument::fromJson(settings.value("timer/state").toByteArray()).object();
    const QString status = s.value("status").toString();
    const qint64 duration = s.value("duration_ms").toInteger(-1);
    if (!QStringList{"idle", "ready", "running", "paused", "expired"}.contains(status) || duration < 0 || duration > qint64(MaxSeconds)*1000) return;
    if ((status == "running" || status == "expired") && s.value("deadline_utc_ms").toInteger() <= 0) return;
    m_status = status;
    m_duration = duration;
    m_remaining = s.value("remaining_ms").toInteger();
    m_deadline = s.value("deadline_utc_ms").toInteger();
    m_version = s.value("version").toInteger();
    m_expiredNotified = settings.value("timer/expiredNotified", status == "expired" || (status == "paused" && m_remaining < 0)).toBool();
    for (auto value : s.value("warnings_fired_seconds").toArray()) {
        const int threshold = value.toInt();
        if (threshold == 300 || threshold == 120 || threshold == 60) m_fired.insert(threshold);
    }
}
void TimerEngine::tick() {
    if (m_status != "running") return;
    const qint64 ms = remaining();
    bool changed = false;
    for (int threshold : {300, 120, 60}) {
        if (ms <= threshold*1000 && threshold*1000 < m_duration && !m_fired.contains(threshold)) {
            m_fired.insert(threshold);
            emit warning(threshold);
            changed = true;
        }
    }
    if (ms <= 0) {
        m_status = "expired";
        m_expiredNotified = true;
        emit expired();
        changed = true;
    }
    if (changed) commit();
}
bool TimerEngine::apply(const QJsonObject &cmd, QString *code, QString *detail) {
    auto fail = [&](const QString &c, const QString &d) { if (code) *code = c; if (detail) *detail = d; return false; };
    const QString event = cmd.value("event").toString();
    if (!QStringList{"set_duration", "start_pause", "start", "pause", "resume", "reset", "extend", "subtract", "get_state", "stop"}.contains(event))
        return fail("invalid_command", "unknown event");
    for (auto it = cmd.begin(); it != cmd.end(); ++it) if (it.key() != "event" && it.key() != "seconds") return fail("invalid_command", "unknown field");
    int seconds = 0;
    if (event == "set_duration" || event == "extend" || event == "subtract") {
        const QJsonValue value = cmd.value("seconds");
        const double n = value.toDouble(-1);
        if (value.isUndefined() && (event == "extend" || event == "subtract")) seconds = 60;
        else if (!value.isDouble() || !std::isfinite(n) || std::floor(n) != n || n < 1 || n > MaxSeconds)
            return fail("invalid_seconds", "seconds must be an integer from 1 to 86400");
        else seconds = int(n);
    } else if (cmd.contains("seconds")) return fail("invalid_command", "seconds is not valid for this event");
    // Stop cancels the timer atomically; do not emit overdue alarms first.
    if (event == "stop") {
        m_status = "idle";
        m_duration = m_remaining = m_deadline = 0;
        m_fired.clear(); m_expiredNotified = false;
        commit();
        emit commandExecuted(event);
        return true;
    }
    tick();
    QString action = event;
    if (action == "start_pause") {
        if (m_status == "ready") action = "start";
        else if (m_status == "running" || m_status == "expired") action = "pause";
        else if (m_status == "paused") action = "resume";
        else return fail("invalid_state", "timer must be ready, running, paused, or expired");
    }
    if (action == "get_state") return true;
    if (action == "set_duration") {
        m_duration = m_remaining = qint64(seconds)*1000;
        m_deadline = 0; m_status = "ready"; m_fired.clear(); m_expiredNotified = false;
    } else if (action == "start" || action == "resume") {
        if (m_status != (action == "start" ? "ready" : "paused")) return fail("invalid_state", "timer is not ready for this action");
        m_deadline = now() + m_remaining;
        m_status = m_remaining <= 0 && m_expiredNotified ? "expired" : "running";
    } else if (action == "pause") {
        if (m_status != "running" && m_status != "expired") return fail("invalid_state", "timer must be running or expired");
        m_remaining = remaining(); m_deadline = 0; m_status = "paused";
    } else if (action == "reset") {
        m_remaining = m_duration; m_deadline = 0; m_fired.clear(); m_expiredNotified = false;
        m_status = m_duration > 0 ? "ready" : "idle";
    } else if (action == "subtract") {
        if (m_status != "running" && m_status != "paused" && m_status != "expired") return fail("invalid_state", "timer must be running, paused, or expired");
        if (m_status == "paused") {
            const qint64 value = m_remaining - qint64(seconds)*1000;
            m_remaining = m_expiredNotified ? value : qMax(qint64(0), value);
        }
        else {
            m_deadline -= qint64(seconds)*1000;
            if (m_status == "running") {
                const qint64 ms = remaining();
                for (int threshold : {300, 120, 60}) {
                    if (ms <= threshold*1000 && threshold*1000 < m_duration && !m_fired.contains(threshold)) {
                        m_fired.insert(threshold);
                        emit warning(threshold);
                    }
                }
                if (ms <= 0) { m_status = "expired"; m_expiredNotified = true; emit expired(); }
            }
        }
    } else if (action == "extend") {
        if (m_status != "running" && m_status != "paused" && m_status != "expired") return fail("invalid_state", "timer must be running, paused, or expired");
        if (m_status == "paused") m_remaining += qint64(seconds)*1000;
        else { m_deadline += qint64(seconds)*1000; if (remaining() > 0) m_status = "running"; }
        const qint64 ms = remaining();
        if (ms > 0) m_expiredNotified = false;
        for (int threshold : {300, 120, 60}) if (ms > threshold*1000) m_fired.remove(threshold);
    }
    commit();
    emit commandExecuted(event);
    return true;
}
