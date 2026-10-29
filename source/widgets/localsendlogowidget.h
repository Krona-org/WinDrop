#pragma once
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

class LocalSendLogoWidget : public QWidget {
    Q_OBJECT
public:
    explicit LocalSendLogoWidget(QWidget *parent = nullptr)
        : QWidget(parent) {
        setFixedSize(140, 140);

        // Таймер для плавного вращения внешнего кольца лепестков
        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, [this]() {
            m_angle += 0.8;
            if (m_angle >= 360.0) m_angle -= 360.0;

            // Легкая пульсация масштаба центрального круга (дыхание)
            m_pulsePhase += 0.05;
            m_pulseScale = 1.0 + 0.05 * std::sin(m_pulsePhase);

            update();
        });
        m_timer->start(16); // ~60 FPS
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        QColor tealColor("#74D4C0");

        double cx = width() / 2.0;
        double cy = height() / 2.0;

        // Центральный пульсирующий круг
        double baseRadius = 32.0 * m_pulseScale;
        p.setBrush(tealColor);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(cx, cy), baseRadius, baseRadius);

        // Внешнее вращающееся кольцо из 8 дуг-лепестков
        int petals = 8;
        double outerR = 64.0;
        double innerR = 52.0;
        double spanAngle = 30.0;

        p.save();
        p.translate(cx, cy);
        p.rotate(m_angle);
        p.translate(-cx, -cy);

        for (int i = 0; i < petals; ++i) {
            double startAngle = i * 45.0 + 7.5;
            QPainterPath path;

            QRectF outerRect(cx - outerR, cy - outerR, outerR * 2, outerR * 2);
            QRectF innerRect(cx - innerR, cy - innerR, innerR * 2, innerR * 2);

            path.arcMoveTo(outerRect, startAngle);
            path.arcTo(outerRect, startAngle, spanAngle);
            path.arcTo(innerRect, startAngle + spanAngle, -spanAngle);
            path.closeSubpath();

            p.setBrush(tealColor);
            p.drawPath(path);
        }
        p.restore();
    }

private:
    QTimer *m_timer = nullptr;
    double m_angle = 0.0;
    double m_pulsePhase = 0.0;
    double m_pulseScale = 1.0;
};
