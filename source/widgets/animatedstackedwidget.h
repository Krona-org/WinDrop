#pragma once
#include <QStackedWidget>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QEasingCurve>

class AnimatedStackedWidget : public QStackedWidget {
    Q_OBJECT

public:
    explicit AnimatedStackedWidget(QWidget *parent = nullptr)
        : QStackedWidget(parent) {}

    void slideToPage(int newIndex) {
        if (newIndex < 0 || newIndex >= count()) return;
        if (newIndex == currentIndex()) return;
        if (m_isAnimating) return;

        m_isAnimating = true;

        QWidget *next = widget(newIndex);
        setCurrentIndex(newIndex);

        // Плавный Fade-In эффект (проявление прозрачности от 0.0 до 1.0)
        auto *opacityEffect = new QGraphicsOpacityEffect(next);
        next->setGraphicsEffect(opacityEffect);

        auto *anim = new QPropertyAnimation(opacityEffect, "opacity", this);
        anim->setDuration(130);
        anim->setStartValue(0.2);
        anim->setEndValue(1.0);
        anim->setEasingCurve(QEasingCurve::OutCubic);

        connect(anim, &QPropertyAnimation::finished, this, [this, next, opacityEffect, anim]() {
            next->setGraphicsEffect(nullptr);
            m_isAnimating = false;
            anim->deleteLater();
        });

        anim->start();
    }

private:
    bool m_isAnimating = false;
};
