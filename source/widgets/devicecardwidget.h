#pragma once
#include <QWidget>
#include <QLabel>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPainter>
#include <QCheckBox>
#include <QFrame>
#include "localsendmodels.h"

class DeviceCardWidget : public QFrame {
    Q_OBJECT
public:
    explicit DeviceCardWidget(const DeviceItem &device, bool selectable = false, QWidget *parent = nullptr)
        : QFrame(parent), m_device(device), m_selectable(selectable) {
        setProperty("class", "surfaceCard surfaceCardHover");
        setupUI();
    }

    QString getDeviceId() const { return m_device.id; }
    bool isSelected() const { return m_checkBox ? m_checkBox->isChecked() : false; }

signals:
    void sendRequested(const QString &deviceId);

protected:
    void mousePressEvent(QMouseEvent *event) override {
        QFrame::mousePressEvent(event);
        if (m_selectable && m_checkBox) {
            m_checkBox->setChecked(!m_checkBox->isChecked());
        } else {
            emit sendRequested(m_device.id);
        }
    }

private:
    DeviceItem m_device;
    bool m_selectable;
    QCheckBox *m_checkBox = nullptr;

    void setupUI() {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(14, 12, 14, 12);
        layout->setSpacing(14);

        if (m_selectable) {
            m_checkBox = new QCheckBox(this);
            m_checkBox->setStyleSheet(
                "QCheckBox::indicator { width: 18px; height: 18px; border-radius: 4px; border: 2px solid #505854; background: #181B19; }"
                "QCheckBox::indicator:checked { background-color: #00BFA5; border-color: #00BFA5; }"
            );
            layout->addWidget(m_checkBox);
        }

        // Круглая иконка устройства в стиле LocalSend
        auto *iconLabel = new QLabel(m_device.icon, this);
        iconLabel->setFixedSize(48, 48);
        iconLabel->setAlignment(Qt::AlignCenter);
        iconLabel->setStyleSheet(
            "background-color: #272C29; color: #80E5D4; border-radius: 24px; font-size: 22px;"
        );
        layout->addWidget(iconLabel);

        // Инфо об устройстве
        auto *infoLayout = new QVBoxLayout();
        infoLayout->setSpacing(3);

        auto *titleRow = new QHBoxLayout();
        auto *aliasLabel = new QLabel(m_device.alias, this);
        aliasLabel->setStyleSheet("font-weight: 700; font-size: 14px; color: #FFFFFF;");
        titleRow->addWidget(aliasLabel);

        if (m_device.isOnline) {
            auto *badge = new QLabel("В сети", this);
            badge->setStyleSheet("background-color: #005047; color: #80E5D4; font-size: 10px; font-weight: bold; border-radius: 8px; padding: 2px 7px;");
            titleRow->addWidget(badge);
        }
        titleRow->addStretch();
        infoLayout->addLayout(titleRow);

        auto *subLabel = new QLabel(QString("%1 • %2").arg(m_device.deviceType, m_device.ip), this);
        subLabel->setStyleSheet("font-size: 12px; color: #8C938F;");
        infoLayout->addWidget(subLabel);

        layout->addLayout(infoLayout, 1);

        // Стрелочка / кнопка отправки
        auto *actionLabel = new QLabel("Отправить ➤", this);
        actionLabel->setStyleSheet("color: #00BFA5; font-weight: 600; font-size: 12px; padding-right: 4px;");
        layout->addWidget(actionLabel);
    }
};

class FileItemWidget : public QFrame {
    Q_OBJECT
public:
    explicit FileItemWidget(const PayloadItem &item, QWidget *parent = nullptr)
        : QFrame(parent), m_item(item) {
        setStyleSheet(
            "FileItemWidget { background-color: #232725; border-radius: 10px; border: 1px solid #313633; }"
        );
        setupUI();
    }

signals:
    void removeRequested(const QString &id);

private:
    PayloadItem m_item;

    void setupUI() {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(10, 8, 10, 8);
        layout->setSpacing(10);

        QString iconText = "📄";
        if (m_item.type == PayloadType::Folder) iconText = "📁";
        else if (m_item.type == PayloadType::Text) iconText = "💬";
        else if (m_item.type == PayloadType::Media) iconText = "🖼";

        auto *icon = new QLabel(iconText, this);
        icon->setStyleSheet("font-size: 20px;");
        layout->addWidget(icon);

        auto *info = new QVBoxLayout();
        info->setSpacing(2);
        auto *name = new QLabel(m_item.name, this);
        name->setStyleSheet("font-weight: 600; font-size: 13px; color: #FFFFFF;");
        auto *size = new QLabel(m_item.sizeStr, this);
        size->setStyleSheet("font-size: 11px; color: #8C938F;");
        info->addWidget(name);
        info->addWidget(size);
        layout->addLayout(info, 1);

        auto *btnDel = new QLabel("✕", this);
        btnDel->setCursor(Qt::PointingHandCursor);
        btnDel->setStyleSheet("color: #8C938F; font-size: 14px; font-weight: bold; padding: 4px;");
        layout->addWidget(btnDel);
    }
};

