#pragma once
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QLabel>
#include <QVBoxLayout>
#include <QIcon>
#include "localsendtheme.h"

class DropOverlayWidget : public QWidget {
    Q_OBJECT
public:
    explicit DropOverlayWidget(QWidget *parent = nullptr)
        : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        hide();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        // 1. Полупрозрачное затемнение
        p.fillRect(rect(), QColor(10, 14, 12, 225));

        // 2. Пунктирная янтарная рамка
        QRectF box = rect().adjusted(24, 24, -24, -24);
        QPen pen(QColor(245, 166, 68, 220), 2.2, Qt::DashLine);
        pen.setDashPattern({6, 4});
        p.setPen(pen);
        p.setBrush(QColor(24, 32, 28, 140));
        p.drawRoundedRect(box, 18, 18);

        // 3. Иконка облака/переноса
        QIcon dropIcon(":/resources/icons/drop.svg");
        int iconSize = 56;
        QRect iconRect((width() - iconSize) / 2, height() / 2 - 58, iconSize, iconSize);
        dropIcon.paint(&p, iconRect, Qt::AlignCenter);

        // 4. Текст
        p.setPen(QColor("#FFFFFF"));
        QFont titleFont = p.font();
        titleFont.setPixelSize(18);
        titleFont.setWeight(QFont::Bold);
        p.setFont(titleFont);
        QRect textRect(0, height() / 2 + 10, width(), 30);
        p.drawText(textRect, Qt::AlignCenter, "Отпустите файлы или папки здесь для отправки");

        p.setPen(QColor("#A89F95"));
        QFont subFont = p.font();
        subFont.setPixelSize(13);
        subFont.setWeight(QFont::Normal);
        p.setFont(subFont);
        QRect subRect(0, height() / 2 + 42, width(), 24);
        p.drawText(subRect, Qt::AlignCenter, "WinDrop автоматически подготовит их к быстрой передаче");
    }
};

