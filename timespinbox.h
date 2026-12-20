#ifndef TIME_SPINBOX_H
#define TIME_SPINBOX_H
#include <QSpinBox>
class TimeSpinBox : public QSpinBox {
public:
    explicit TimeSpinBox(QWidget *parent=nullptr): QSpinBox(parent) { setButtonSymbols(QAbstractSpinBox::NoButtons); }
protected:
    QString textFromValue(int value) const override { return QString::number(value).rightJustified(2,QLatin1Char('0')); }
};
#endif
