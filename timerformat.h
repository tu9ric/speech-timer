#ifndef TIMER_FORMAT_H
#define TIMER_FORMAT_H
#include <QString>
inline QString formatTimerTime(qint64 milliseconds) {
    // Countdown rounds up; overtime shows only fully elapsed seconds.
    const qint64 seconds = milliseconds > 0
        ? milliseconds / 1000 + (milliseconds % 1000 != 0)
        : -(milliseconds / 1000);
    const QString sign = milliseconds < 0 && seconds > 0 ? QString::fromUtf8("−") : QString();
    return sign + QString("%1:%2").arg(seconds/60,2,10,QLatin1Char('0')).arg(seconds%60,2,10,QLatin1Char('0'));
}
#endif
