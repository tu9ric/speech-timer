#ifndef PORTSELECTION_H
#define PORTSELECTION_H
#include <QList>
#include <QString>
#include <QStringList>

inline bool isCp210xPort(const QString &description, const QString &manufacturer = {}, quint16 vendorId = 0) {
    return (description + " " + manufacturer).contains("CP210", Qt::CaseInsensitive) || vendorId == 0x10c4;
}
struct TimerPortCandidate { QString name; bool stm = false; bool usb = false; bool cp210x = false; };
inline QStringList timerProbePorts(const QList<TimerPortCandidate> &ports, const QString &saved = {}) {
    QStringList cp210x, stm, usb, other;
    for (const auto &port : ports) {
        if (port.cp210x) cp210x.append(port.name);
        else if (port.stm) stm.append(port.name);
        else if (port.usb) usb.append(port.name);
        else other.append(port.name);
    }
    // A saved port stays first only within its priority group.
    for (auto *group : {&cp210x, &stm, &usb, &other})
        if (!saved.isEmpty() && group->removeOne(saved)) group->prepend(saved);
    QStringList result = cp210x + stm + usb + other;
    result.removeDuplicates();
    return result;
}
#endif
