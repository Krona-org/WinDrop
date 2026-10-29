#pragma once
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <cmath>

class WindropAutumnLogo : public QWidget {
    Q_OBJECT
public:
    explicit WindropAutumnLogo(QWidget *parent = nullptr)
        : QWidget(parent) {
        setFixedSize(160, 160);

        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, [this]() {
            m_angleOuter += 0.6; // плавное вращение внешнего кольца
            if (m_angleOuter >= 360.0) m_angleOuter -= 360.0;

            m_angleInner -= 0.9; // контр-вращение внутренних лепестков
            if (m_angleInner <= -360.0) m_angleInner += 360.0;

            // Дыхание (пульсация) капли в центре
            m_phase += 0.045;
            m_scale = 1.0 + 0.04 * std::sin(m_phase);

            update();
        });
        m_timer->start(16); // ~60 FPS
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        double cx = width() / 2.0;
        double cy = height() / 2.0;

        // Теплая осенняя палитра (золото, медь, мягкий теплый янтарь)
        QColor copperGlow(235, 138, 62, 50);
        QColor amberGold(245, 166, 68);
        QColor warmOrange(230, 110, 45);

        // 1. Мягкое фоновое сияние (halo glow)
        p.setBrush(copperGlow);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(cx, cy), 68, 68);

        // 2. Внешнее орбитальное кольцо из 12 золотистых сегментов-дуг
        p.save();
        p.translate(cx, cy);
        p.rotate(m_angleOuter);
        p.translate(-cx, -cy);

        double outerR = 64.0;
        double innerR = 56.0;
        int segments = 12;
        double span = 20.0;

        for (int i = 0; i < segments; ++i) {
            double start = i * 30.0 + 5.0;
            QPainterPath path;
            QRectF oRect(cx - outerR, cy - outerR, outerR * 2, outerR * 2);
            QRectF iRect(cx - innerR, cy - innerR, innerR * 2, innerR * 2);

            path.arcMoveTo(oRect, start);
            path.arcTo(oRect, start, span);
            path.arcTo(iRect, start + span, -span);
            path.closeSubpath();

            // Чередование яркости сегментов для эффекта мерцания
            int alpha = (i % 2 == 0) ? 220 : 160;
            p.setBrush(QColor(245, 166, 68, alpha));
            p.drawPath(path);
        }
        p.restore();

        // 3. Внутреннее контр-вращающееся кольцо из 6 теплых дуг
        p.save();
        p.translate(cx, cy);
        p.rotate(m_angleInner);
        p.translate(-cx, -cy);

        double inOuterR = 48.0;
        double inInnerR = 42.0;
        int inSegments = 6;
        double inSpan = 40.0;

        for (int i = 0; i < inSegments; ++i) {
            double start = i * 60.0 + 10.0;
            QPainterPath inPath;
            QRectF oR(cx - inOuterR, cy - inOuterR, inOuterR * 2, inOuterR * 2);
            QRectF iR(cx - inInnerR, cy - inInnerR, inInnerR * 2, inInnerR * 2);

            inPath.arcMoveTo(oR, start);
            inPath.arcTo(oR, start, inSpan);
            inPath.arcTo(iR, start + inSpan, -inSpan);
            inPath.closeSubpath();

            p.setBrush(QColor(230, 110, 45, 190));
            p.drawPath(inPath);
        }
        p.restore();

        // 4. Центральная анимированная капля WinDrop ("Капля ветра и осени")
        p.save();
        p.translate(cx, cy);
        p.scale(m_scale, m_scale);
        p.translate(-cx, -cy);

        QPainterPath dropPath;
        // Вершина капли направлена вверх
        dropPath.moveTo(cx, cy - 22);
        dropPath.cubicTo(cx + 18, cy - 6, cx + 20, cy + 12, cx, cy + 20);
        dropPath.cubicTo(cx - 20, cy + 12, cx - 18, cy - 6, cx, cy - 22);

        // Градиент от янтаря к теплому медно-красному
        QLinearGradient dropGrad(cx, cy - 22, cx, cy + 20);
        dropGrad.setColorAt(0.0, QColor(255, 195, 105));
        dropGrad.setColorAt(1.0, QColor(215, 85, 30));

        p.setBrush(dropGrad);
        p.setPen(QPen(QColor(255, 225, 160, 180), 1.2));
        p.drawPath(dropPath);

        // Блик света на капле
        p.setBrush(QColor(255, 255, 255, 140));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QRectF(cx - 6, cy - 10, 5, 8));

        p.restore();
    }

private:
    QTimer *m_timer = nullptr;
    double m_angleOuter = 0.0;
    double m_angleInner = 0.0;
    double m_phase = 0.0;
    double m_scale = 1.0;
};

