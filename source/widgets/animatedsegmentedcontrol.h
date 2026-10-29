#pragma once
#include <QWidget>
#include <QPainter>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <vector>
#include <QString>

class AnimatedSegmentedControl : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal pillX READ pillX WRITE setPillX)

public:
    explicit AnimatedSegmentedControl(const std::vector<QString> &items, int selectedIndex = 0, QWidget *parent = nullptr)
        : QWidget(parent), m_items(items), m_currentIndex(selectedIndex) {
        setFixedSize(360, 44);
        setCursor(Qt::PointingHandCursor);

        m_itemWidth = (width() - 8.0) / static_cast<double>(m_items.size());
        m_pillX = 4.0 + m_currentIndex * m_itemWidth;

        m_anim = new QPropertyAnimation(this, "pillX", this);
        m_anim->setDuration(220);
        m_anim->setEasingCurve(QEasingCurve::InOutCubic);
    }

    int currentIndex() const { return m_currentIndex; }

    void setCurrentIndex(int index) {
        if (index >= 0 && index < static_cast<int>(m_items.size()) && index != m_currentIndex) {
            m_currentIndex = index;

            m_anim->stop();
            m_anim->setStartValue(m_pillX);
            m_anim->setEndValue(4.0 + m_currentIndex * m_itemWidth);
            m_anim->start();

            emit indexChanged(m_currentIndex);
        }
    }

    qreal pillX() const { return m_pillX; }
    void setPillX(qreal val) {
        m_pillX = val;
        update();
    }

signals:
    void indexChanged(int index);

protected:
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            int clickedIndex = static_cast<int>((event->position().x() - 4.0) / m_itemWidth);
            if (clickedIndex >= 0 && clickedIndex < static_cast<int>(m_items.size())) {
                setCurrentIndex(clickedIndex);
            }
        }
    }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        // 1. Внешняя контурная рамка-капсула (высота 44, радиус 22)
        QRectF outerRect(1, 1, width() - 2, height() - 2);
        p.setBrush(QColor(16, 20, 18, 180));
        p.setPen(QPen(QColor(220, 130, 60, 80), 1.6));
        p.drawRoundedRect(outerRect, 21, 21);

        // 2. Скользящая плашка-пилюля осеннего теплого оттенка
        QRectF pillRect(m_pillX, 4.0, m_itemWidth, height() - 8.0);
        QLinearGradient pillGrad(pillRect.topLeft(), pillRect.bottomRight());
        pillGrad.setColorAt(0.0, QColor(225, 115, 45, 220));
        pillGrad.setColorAt(1.0, QColor(190, 85, 30, 220));

        p.setBrush(pillGrad);
        p.setPen(QPen(QColor(245, 166, 68, 100), 1.0));
        p.drawRoundedRect(pillRect, 18, 18);

        // 3. Текст элементов
        QFont font = p.font();
        font.setPixelSize(13);
        font.setFamily("Segoe UI");

        for (size_t i = 0; i < m_items.size(); ++i) {
            QRectF textRect(4.0 + i * m_itemWidth, 0, m_itemWidth, height());

            if (static_cast<int>(i) == m_currentIndex) {
                font.setWeight(QFont::Bold);
                p.setFont(font);
                p.setPen(QColor("#FFFFFF"));
            } else {
                font.setWeight(QFont::Normal);
                p.setFont(font);
                p.setPen(QColor("#C8BFB5"));
            }

            p.drawText(textRect, Qt::AlignCenter, m_items[i]);
        }
    }

private:
    std::vector<QString> m_items;
    int m_currentIndex;
    double m_itemWidth;
    qreal m_pillX;
    QPropertyAnimation *m_anim = nullptr;
};

