#ifndef TIMERENGINE_H
#define TIMERENGINE_H

#include <QObject>
#include <QJsonObject>
#include <QSet>
#include <QTimer>
#include <functional>

class TimerEngine : public QObject {
    Q_OBJECT
public:
    explicit TimerEngine(QObject *parent = nullptr, std::function<qint64()> clock = {}, const QString &settingsFile = {});
    QJsonObject snapshot() const;
    bool apply(const QJsonObject &command, QString *code = nullptr, QString *detail = nullptr);
    void tick();
    static constexpr int MaxSeconds = 86400;
signals:
    void stateChanged();
    void warning(int seconds);
    void expired();
    void commandExecuted(const QString &event);
private:
    qint64 now() const;
    qint64 remaining() const;
    QString phase(qint64 remainingMs) const;
    void commit();
    void restore();
    std::function<qint64()> m_clock;
    QString m_settingsFile;
    QString m_status = "idle";
    qint64 m_duration = 0;
    qint64 m_remaining = 0;
    qint64 m_deadline = 0;
    qint64 m_version = 0;
    bool m_expiredNotified = false;
    QSet<int> m_fired;
    QTimer m_tick;
};
#endif
