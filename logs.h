#ifndef LOGS_H
#define LOGS_H
#include <QObject>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QStringList>
#include <functional>

class Logs : public QObject {
    Q_OBJECT
public:
    explicit Logs(QObject *parent = nullptr, const QString &directory = {}, std::function<qint64()> clock = {});
    QString directory() const { return m_directory; }
    QString csvPath() const;
    static QStringList headers();
    QList<QStringList> rows() const { return m_rows; }
    void observe(const QJsonObject &state);
    void finish();
    bool exportCsv(const QString &path);
signals:
    void logError(QString message);
    void recordsChanged();
private:
    qint64 now() const;
    void saveRecord();
    QByteArray csv() const;
    bool writeCsv(const QString &path);
    QString m_directory;
    QList<QStringList> m_rows;
    QElapsedTimer m_elapsed;
    std::function<qint64()> m_clock;
    bool m_session = false, m_running = false;
    qint64 m_lastTime = 0, m_activeMs = 0, m_remainingMs = 0;
    qint64 m_lastSavedSecond = -1;
    int m_row = -1, m_nextNumber = 1;
    QString m_started;
};
#endif
