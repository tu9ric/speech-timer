#ifndef TIMER_THEME_H
#define TIMER_THEME_H
#include <QApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QPalette>
#include <QStyleFactory>
#include <QStyleHints>

namespace TimerTheme {
inline QPalette lightPalette() {
    QPalette p;
    p.setColor(QPalette::Window, Qt::white);
    p.setColor(QPalette::WindowText, QColor("#263b45"));
    p.setColor(QPalette::Base, Qt::white);
    p.setColor(QPalette::AlternateBase, QColor("#f5f8fa"));
    p.setColor(QPalette::Text, QColor("#263b45"));
    p.setColor(QPalette::Button, Qt::white);
    p.setColor(QPalette::ButtonText, QColor("#263b45"));
    p.setColor(QPalette::Highlight, QColor("#397e94"));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::ToolTipBase, Qt::white);
    p.setColor(QPalette::ToolTipText, QColor("#263b45"));
    p.setColor(QPalette::PlaceholderText, QColor("#8b9ca5"));
    p.setColor(QPalette::Light, Qt::white);
    p.setColor(QPalette::Midlight, QColor("#f1f5f7"));
    p.setColor(QPalette::Mid, QColor("#dbe4e9"));
    p.setColor(QPalette::Dark, QColor("#a6b5bd"));
    p.setColor(QPalette::Shadow, QColor("#dbe4e9"));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor("#9baab3"));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#9baab3"));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#9baab3"));
    p.setColor(QPalette::Disabled, QPalette::Button, QColor("#f5f7f9"));
    return p;
}
class PaletteGuard : public QObject {
public:
    explicit PaletteGuard(QObject *parent): QObject(parent) {}
    bool eventFilter(QObject *, QEvent *event) override {
        if (event->type() == QEvent::ApplicationPaletteChange && !resetting && QApplication::palette() != lightPalette()) {
            resetting = true;
            QApplication::setPalette(lightPalette());
            resetting = false;
        }
        return false;
    }
private:
    bool resetting = false;
};
inline void apply(QApplication &application) {
    application.setStyle(QStyleFactory::create("Fusion"));
    application.styleHints()->setColorScheme(Qt::ColorScheme::Light);
    QObject::connect(application.styleHints(), &QStyleHints::colorSchemeChanged, &application, [&application](Qt::ColorScheme scheme) {
        if (scheme != Qt::ColorScheme::Light) application.styleHints()->setColorScheme(Qt::ColorScheme::Light);
    });
    application.setPalette(lightPalette());
    application.installEventFilter(new PaletteGuard(&application));
    for (const QString &weight : {QString("Regular"),QString("Medium"),QString("SemiBold"),QString("Bold")})
        QFontDatabase::addApplicationFont(":/timer/assets/Inter-" + weight + ".ttf");
    QFont font("Inter");
    font.setPixelSize(14);
    application.setFont(font);
}
}
#endif
