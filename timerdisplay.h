#ifndef TIMER_DISPLAY_H
#define TIMER_DISPLAY_H
#include <QLabel>
// Keep layout hints stable while the font adapts to the available display area.
class TimerDisplayLabel : public QLabel {
public:
    explicit TimerDisplayLabel(QWidget *parent=nullptr): QLabel(parent) { setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding); }
    QSize sizeHint() const override { return QSize(680,240); }
    QSize minimumSizeHint() const override { return QSize(200,150); }
};
#endif
