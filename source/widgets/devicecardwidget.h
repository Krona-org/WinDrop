#pragma once
#include <QWidget>
#include <QLabel>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPainter>
#include <QIcon>
#include <QFrame>
#include <QMouseEvent>
#include "localsendmodels.h"
#include "localsendtheme.h"

class DeviceCardWidget : public QFrame {
    Q_OBJECT
public:
    explicit DeviceCardWidget(const DeviceItem &device, QWidget *parent = nullptr)
        : QFrame(parent), m_device(device) {
        setProperty("class", "deviceBannerCard");
        setFixedHeight(72);
        setCursor(Qt::PointingHandCursor);
        setupUI();
    }

    QString getDeviceId() const { return m_device.id; }
    QString getDeviceAlias() const { return m_device.alias; }

signals:
    void sendRequested(const QString &deviceId);

protected:
    void mousePressEvent(QMouseEvent *event) override {
        QFrame::mousePressEvent(event);
        if (event->button() == Qt::LeftButton) {
            emit sendRequested(m_device.id);
        }
    }

private:
    DeviceItem m_device;

    void setupUI() {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(18, 12, 18, 12);
        layout->setSpacing(14);

        // Иконка типа устройства (ПК или смартфон)
        auto *devIcon = new QLabel(this);
        devIcon->setFixedSize(40, 40);
        devIcon->setAlignment(Qt::AlignCenter);
        devIcon->setStyleSheet(
            "background-color: rgba(255, 255, 255, 0.05);"
            "border: 1px solid rgba(255, 255, 255, 0.10);"
            "border-radius: 20px;"
        );

        QString iconPath = (m_device.deviceType == "Android" || m_device.deviceType == "iOS")
            ? ":/resources/icons/phone.svg"
            : ":/resources/icons/laptop.svg";
        devIcon->setPixmap(QIcon(iconPath).pixmap(22, 22));
        layout->addWidget(devIcon);

        // Инфо об устройстве
        auto *devInfo = new QVBoxLayout();
        devInfo->setSpacing(2);

        auto *titleRow = new QHBoxLayout();
        titleRow->setSpacing(8);

        auto *name = new QLabel(m_device.alias, this);
        name->setStyleSheet("font-weight: 600; font-size: 14px; color: #FFFFFF;");
        titleRow->addWidget(name);

        if (m_device.isOnline) {
            auto *badge = new QLabel("В сети", this);
            badge->setStyleSheet(
                "background-color: rgba(220, 110, 45, 0.22);"
                "color: #F8B368;"
                "font-size: 10px;"
                "font-weight: 700;"
                "border: 1px solid rgba(245, 166, 68, 0.45);"
                "border-radius: 8px;"
                "padding: 1px 7px;"
            );
            titleRow->addWidget(badge);
        }
        titleRow->addStretch();
        devInfo->addLayout(titleRow);

        auto *ip = new QLabel(QString("%1 • %2").arg(m_device.deviceType, m_device.ip), this);
        ip->setStyleSheet("font-size: 12px; color: #A89F95;");
        devInfo->addWidget(ip);

        layout->addLayout(devInfo, 1);

        // Текст "Отправить" с мягким янтарным акцентом
        auto *sendHint = new QLabel("Отправить  ➔", this);
        sendHint->setStyleSheet("color: #F8B368; font-weight: 600; font-size: 13px;");
        layout->addWidget(sendHint);
    }
};
