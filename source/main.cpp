#include <QApplication>
#include <QFontDatabase>
#include <QIcon>
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    a.setWindowIcon(QIcon(":/resources/icons/windrop_logo.svg"));

    // Подгрузка премиального геометрического гротеска Inter
    int fontId = QFontDatabase::addApplicationFont(":/resources/fonts/Inter.ttf");
    if (fontId != -1) {
        QStringList fontFamilies = QFontDatabase::applicationFontFamilies(fontId);
        if (!fontFamilies.isEmpty()) {
            QFont defaultFont(fontFamilies.first(), 10);
            defaultFont.setStyleStrategy(QFont::PreferAntialias);
            QApplication::setFont(defaultFont);
        }
    }

    MainWindow w;
    w.show();

    return a.exec();
}
