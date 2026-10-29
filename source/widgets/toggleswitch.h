#pragma once
#include <QWidget>
#include <QPainter>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QEasingCurve>

class ToggleSwitch : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal offset READ offset WRITE setOffset)
    Q_PROPERTY(qreal trackColorProgress READ trackColorProgress WRITE setTrackColorProgress)

public:
    explicit ToggleSwitch(bool checked = false, QWidget *parent = nullptr)
        : QWidget(parent), m_checked(checked) {
        setFixedSize(52, 32);
        setCursor(Qt::PointingHandCursor);

        // Начальные координаты ползунка
        // Выключено: x = 8.0, Включено: x = 24.0
        m_offset = checked ? 24.0 : 8.0;
        m_trackColorProgress = checked ? 1.0 : 0.0;

        m_offsetAnim = new QPropertyAnimation(this, "offset", this);
        m_offsetAnim->setDuration(220);
        m_offsetAnim->setEasingCurve(QEasingCurve::InOutCubic);

        m_colorAnim = new QPropertyAnimation(this, "trackColorProgress", this);
        m_colorAnim->setDuration(220);
        m_colorAnim->setEasingCurve(QEasingCurve::InOutCubic);
    }

    bool isChecked() const { return m_checked; }

    void setChecked(bool checked) {
        if (m_checked != checked) {
            m_checked = checked;

            // Анимация перемещения ползунка
            m_offsetAnim->stop();
            m_offsetAnim->setStartValue(m_offset);
            m_offsetAnim->setEndValue(m_checked ? 24.0 : 8.0);
            m_offsetAnim->start();

            // Анимация смены цвета фона
            m_colorAnim->stop();
            m_colorAnim->setStartValue(m_trackColorProgress);
            m_colorAnim->setEndValue(m_checked ? 1.0 : 0.0);
            m_colorAnim->start();

            emit toggled(m_checked);
        }
    }

    qreal offset() const { return m_offset; }
    void setOffset(qreal val) {
        m_offset = val;
        update();
    }

    qreal trackColorProgress() const { return m_trackColorProgress; }
    void setTrackColorProgress(qreal val) {
        m_trackColorProgress = val;
        update();
    }

signals:
    void toggled(bool checked);

protected:
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            setChecked(!m_checked);
        }
    }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        QRectF trackRect(0, 0, 52, 32);

        // Интерполяция цвета трека
        QColor offTrack("#1C2420");
        QColor onTrack("#E6742E"); // теплый осенний оранжево-медный
        int r = offTrack.red() + (onTrack.red() - offTrack.red()) * m_trackColorProgress;
        int g = offTrack.green() + (onTrack.green() - offTrack.green()) * m_trackColorProgress;
        int b = offTrack.blue() + (onTrack.blue() - offTrack.blue()) * m_trackColorProgress;
        QColor currentTrackColor(r, g, b);

        p.setBrush(currentTrackColor);

        // Контур трека (плавно исчезает при включении)
        if (m_trackColorProgress < 0.95) {
            int borderAlpha = 255 * (1.0 - m_trackColorProgress);
            p.setPen(QPen(QColor(220, 130, 60, borderAlpha * 0.4), 2.0));
            p.drawRoundedRect(trackRect.adjusted(1, 1, -1, -1), 15, 15);
        } else {
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(trackRect, 16, 16);
        }

        // Интерполяция размера и цвета ползунка
        // Диаметр от 16px (выкл) до 24px (вкл)
        double thumbDiameter = 16.0 + 8.0 * m_trackColorProgress;
        double thumbY = (32.0 - thumbDiameter) / 2.0;

        QColor offThumb("#9E9285");
        QColor onThumb("#FFFFFF");
        int tr = offThumb.red() + (onThumb.red() - offThumb.red()) * m_trackColorProgress;
        int tg = offThumb.green() + (onThumb.green() - offThumb.green()) * m_trackColorProgress;
        int tb = offThumb.blue() + (onThumb.blue() - offThumb.blue()) * m_trackColorProgress;

        p.setBrush(QColor(tr, tg, tb));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QRectF(m_offset, thumbY, thumbDiameter, thumbDiameter));
    }

private:
    bool m_checked;
    qreal m_offset;
    qreal m_trackColorProgress;
    QPropertyAnimation *m_offsetAnim = nullptr;
    QPropertyAnimation *m_colorAnim = nullptr;
};
