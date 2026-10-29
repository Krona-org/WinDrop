#pragma once
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QShowEvent>
#include <QHideEvent>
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
    }

    void pauseAnimation() {
        m_isPaused = true;
        if (m_timer && m_timer->isActive()) {
            m_timer->stop();
        }
    }

    void resumeAnimation() {
        m_isPaused = false;
        if (isVisible() && m_timer && !m_timer->isActive()) {
            m_timer->start(16); // ~60 FPS
        }
    }

    bool isAnimating() const {
        return m_timer && m_timer->isActive();
    }

protected:
    void showEvent(QShowEvent *event) override {
        QWidget::showEvent(event);
        if (!m_isPaused && m_timer && !m_timer->isActive()) {
            m_timer->start(16);
        }
    }

    void hideEvent(QHideEvent *event) override {
        QWidget::hideEvent(event);
        if (m_timer && m_timer->isActive()) {
            m_timer->stop();
        }
    }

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

        // 4. Центральный пульсирующий логотип WinDrop
        p.save();
        p.translate(cx, cy);
        p.scale(m_scale, m_scale);
        p.translate(-cx, -cy);

        QIcon brandIcon(":/resources/icons/windrop_logo.svg");
        int logoDim = 60;
        QRect logoRect(static_cast<int>(cx - logoDim / 2.0), static_cast<int>(cy - logoDim / 2.0), logoDim, logoDim);
        brandIcon.paint(&p, logoRect, Qt::AlignCenter);

        p.restore();
    }

private:
    QTimer *m_timer = nullptr;
    bool m_isPaused = false;
    double m_angleOuter = 0.0;
    double m_angleInner = 0.0;
    double m_phase = 0.0;
    double m_scale = 1.0;
};
