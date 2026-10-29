#pragma once
#include <QWidget>
#include <QHBoxLayout>
#include <QPushButton>
#include <QIcon>

class TitleBarWidget : public QWidget {
    Q_OBJECT
public:
    explicit TitleBarWidget(QWidget *parent = nullptr)
        : QWidget(parent) {
        setObjectName("windowControlsCluster");
        setFixedHeight(32);
        setupUI();
    }

    void updateMaximizeButton(bool isMaximized) {
        if (m_btnMax) {
            QString iconPath = isMaximized ? ":/resources/icons/restore.svg" : ":/resources/icons/maximize.svg";
            m_btnMax->setIcon(QIcon(iconPath));
            m_btnMax->setToolTip(isMaximized ? "Восстановить" : "Развернуть");
        }
    }

private:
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
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);

        m_btnMin = new QPushButton(this);
        m_btnMin->setIcon(QIcon(":/resources/icons/minimize.svg"));
        m_btnMin->setIconSize(QSize(11, 11));
        m_btnMin->setProperty("class", "titleBarBtn");
        m_btnMin->setToolTip("Свернуть");
        m_btnMin->setCursor(Qt::PointingHandCursor);
        connect(m_btnMin, &QPushButton::clicked, window(), &QWidget::showMinimized);

        m_btnMax = new QPushButton(this);
        m_btnMax->setIcon(QIcon(":/resources/icons/maximize.svg"));
        m_btnMax->setIconSize(QSize(11, 11));
        m_btnMax->setProperty("class", "titleBarBtn");
        m_btnMax->setToolTip("Развернуть");
        m_btnMax->setCursor(Qt::PointingHandCursor);
        connect(m_btnMax, &QPushButton::clicked, this, &TitleBarWidget::toggleMaximize);

        m_btnClose = new QPushButton(this);
        m_btnClose->setIcon(QIcon(":/resources/icons/close.svg"));
        m_btnClose->setIconSize(QSize(11, 11));
        m_btnClose->setObjectName("titleBarBtnClose");
        m_btnClose->setProperty("class", "titleBarBtn");
        m_btnClose->setToolTip("Закрыть");
        m_btnClose->setCursor(Qt::PointingHandCursor);
        connect(m_btnClose, &QPushButton::clicked, window(), &QWidget::close);

        layout->addWidget(m_btnMin);
        layout->addWidget(m_btnMax);
        layout->addWidget(m_btnClose);
    }
};
