#ifndef TIMER_BACKGROUND_H
#define TIMER_BACKGROUND_H
#include <QWidget>
#include <QPainter>
#include <QLinearGradient>
class TimerBackground : public QWidget {
public:
    explicit TimerBackground(QWidget *parent=nullptr): QWidget(parent) { setAutoFillBackground(false); }
    void setAccent(const QColor &color) {
        if (accent != color) { accent=color; update(); }
    }
    QColor accentColor() const { return accent; }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(),Qt::white);
        painter.fillRect(QRect(0,0,width(),3),accent);
        const int fadeHeight=qMin(200,height()/3);
        QLinearGradient fade(0,height()-fadeHeight,0,height());
        QColor top=accent;top.setAlpha(0);
        QColor bottom=accent;bottom.setAlpha(18);
        fade.setColorAt(0,top);fade.setColorAt(1,bottom);
        painter.fillRect(QRect(0,height()-fadeHeight,width(),fadeHeight),fade);
    }
private:
    QColor accent=QColor("#397e94");
};
#endif
