#ifndef CLEAN_COMBOBOX_H
#define CLEAN_COMBOBOX_H
#include <QComboBox>
#include <QStylePainter>
#include <QStyleOptionComboBox>
class CleanComboBox : public QComboBox {
public:
    explicit CleanComboBox(QWidget *parent=nullptr): QComboBox(parent) {}
protected:
    void paintEvent(QPaintEvent *) override {
        QStylePainter painter(this);
        QStyleOptionComboBox option;initStyleOption(&option);
        option.subControls &= ~QStyle::SC_ComboBoxArrow;
        painter.drawComplexControl(QStyle::CC_ComboBox,option);
        painter.drawControl(QStyle::CE_ComboBoxLabel,option);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#708992"),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        const qreal x=width()-20,y=height()/2.0;
        painter.drawPolyline(QPolygonF{QPointF(x-4,y-2),QPointF(x,y+2),QPointF(x+4,y-2)});
    }
};
#endif
