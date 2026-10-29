#pragma once
#include <QWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QMouseEvent>
#include <QIcon>
#include <QPainter>

class TitleBarWidget : public QWidget {
    Q_OBJECT
public:
    explicit TitleBarWidget(QWidget *parent = nullptr)
        : QWidget(parent) {
        setObjectName("customTitleBar");
        setFixedHeight(38);
        setupUI();
    }

    void updateMaximizeButton(bool isMaximized) {
        if (m_btnMax) {
            QString iconPath = isMaximized ? ":/resources/icons/restore.svg" : ":/resources/icons/maximize.svg";
            m_btnMax->setIcon(QIcon(iconPath));
            m_btnMax->setToolTip(isMaximized ? "Восстановить" : "Развернуть");
        }
    }

protected:
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            m_dragPosition = event->globalPosition().toPoint() - window()->frameGeometry().topLeft();
            m_isDragging = true;
            event->accept();
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (m_isDragging && (event->buttons() & Qt::LeftButton)) {
            if (window()->isMaximized()) {
                window()->showNormal();
                updateMaximizeButton(false);
            }
            window()->move(event->globalPosition().toPoint() - m_dragPosition);
            event->accept();
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            m_isDragging = false;
        }
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            toggleMaximize();
        }
    }

private:
    QPoint m_dragPosition;
    bool m_isDragging = false;
    QPushButton *m_btnMin = nullptr;
    QPushButton *m_btnMax = nullptr;
    QPushButton *m_btnClose = nullptr;

    void toggleMaximize() {
        if (window()->isMaximized()) {
            window()->showNormal();
            updateMaximizeButton(false);
        } else {
            window()->showMaximized();
            updateMaximizeButton(true);
        }
    }

    void setupUI() {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(16, 0, 10, 0);
        layout->setSpacing(6);

        // Маленькая капля / лого и название окна
        auto *iconLabel = new QLabel(this);
        iconLabel->setPixmap(QIcon(":/resources/icons/drop.svg").pixmap(16, 16));
        layout->addWidget(iconLabel);

        auto *titleLabel = new QLabel("WinDrop", this);
        titleLabel->setObjectName("titleBarTitle");
        layout->addWidget(titleLabel);

        layout->addStretch();

        // Кнопки управления окном
        m_btnMin = new QPushButton(this);
        m_btnMin->setIcon(QIcon(":/resources/icons/minimize.svg"));
        m_btnMin->setIconSize(QSize(12, 12));
        m_btnMin->setProperty("class", "titleBarBtn");
        m_btnMin->setToolTip("Свернуть");
        connect(m_btnMin, &QPushButton::clicked, window(), &QWidget::showMinimized);

        m_btnMax = new QPushButton(this);
        m_btnMax->setIcon(QIcon(":/resources/icons/maximize.svg"));
        m_btnMax->setIconSize(QSize(12, 12));
        m_btnMax->setProperty("class", "titleBarBtn");
        m_btnMax->setToolTip("Развернуть");
        connect(m_btnMax, &QPushButton::clicked, this, &TitleBarWidget::toggleMaximize);

        m_btnClose = new QPushButton(this);
        m_btnClose->setIcon(QIcon(":/resources/icons/close.svg"));
        m_btnClose->setIconSize(QSize(12, 12));
        m_btnClose->setObjectName("titleBarBtnClose");
        m_btnClose->setProperty("class", "titleBarBtn");
        m_btnClose->setToolTip("Закрыть");
        connect(m_btnClose, &QPushButton::clicked, window(), &QWidget::close);

        layout->addWidget(m_btnMin);
        layout->addWidget(m_btnMax);
        layout->addWidget(m_btnClose);
    }
};

