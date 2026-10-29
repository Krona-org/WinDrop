#pragma once
#include <QPushButton>
#include <QPainter>
#include <QEnterEvent>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QIcon>

class AnimatedTileButton : public QPushButton {
    Q_OBJECT
    Q_PROPERTY(qreal hoverProgress READ hoverProgress WRITE setHoverProgress)

public:
    explicit AnimatedTileButton(const QString &text, const QString &iconPath, QWidget *parent = nullptr)
        : QPushButton(parent), m_title(text), m_icon(iconPath) {
        setFixedSize(98, 86);
        setCursor(Qt::PointingHandCursor);

        m_anim = new QPropertyAnimation(this, "hoverProgress", this);
        m_anim->setDuration(160);
        m_anim->setEasingCurve(QEasingCurve::OutCubic);
    }

    qreal hoverProgress() const { return m_hoverProgress; }
    void setHoverProgress(qreal val) {
        m_hoverProgress = val;
        update();
    }

protected:
    void enterEvent(QEnterEvent *event) override {
        QPushButton::enterEvent(event);
        m_anim->stop();
        m_anim->setStartValue(m_hoverProgress);
        m_anim->setEndValue(1.0);
        m_anim->start();
    }

    void leaveEvent(QEvent *event) override {
        QPushButton::leaveEvent(event);
        m_anim->stop();
        m_anim->setStartValue(m_hoverProgress);
        m_anim->setEndValue(0.0);
        m_anim->start();
    }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        // 1. Фон карточки: глубокое стекло с тонкой серой обводкой rgba(255, 255, 255, 0.12)
        QColor baseColor(24, 32, 28, 190);
        QColor hoverColor(36, 46, 40, 230);
        int r = baseColor.red() + static_cast<int>((hoverColor.red() - baseColor.red()) * m_hoverProgress);
        int g = baseColor.green() + static_cast<int>((hoverColor.green() - baseColor.green()) * m_hoverProgress);
        int b = baseColor.blue() + static_cast<int>((hoverColor.blue() - baseColor.blue()) * m_hoverProgress);

        QRectF rct(0, 0, width(), height());
        p.setBrush(QColor(r, g, b));

        // Серая полупрозрачная рамка в обычном состоянии, плавно теплеющая при наведении
        if (m_hoverProgress > 0.05) {
            int borderAlpha = static_cast<int>(180 * m_hoverProgress);
            p.setPen(QPen(QColor(245, 166, 68, borderAlpha), 1.4));
            p.drawRoundedRect(rct.adjusted(1, 1, -1, -1), 14, 14);
        } else {
            p.setPen(QPen(QColor(255, 255, 255, 32), 1.0)); // 12% серая полупрозрачная кайма
            p.drawRoundedRect(rct.adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
        }

        // 2. Отрисовка векторной иконки (26 x 26) по центру в верхней части
        QRect iconRect((width() - 26) / 2, 15, 26, 26);
        m_icon.paint(&p, iconRect, Qt::AlignCenter);

        // 3. Отрисовка подписи в нижней части
        p.setPen(QColor("#DEE3E0"));
        QFont f = p.font();
        f.setPixelSize(13);
        f.setWeight(QFont::Medium);
        p.setFont(f);

        QRect textRect(0, 48, width(), 26);
        p.drawText(textRect, Qt::AlignCenter, m_title);
    }

private:
    QString m_title;
    QIcon m_icon;
    qreal m_hoverProgress = 0.0;
    QPropertyAnimation *m_anim = nullptr;
};
