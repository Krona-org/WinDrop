#pragma once
#include <QWidget>
#include <QLabel>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include "chatmodels.h"

class AvatarWidget : public QWidget {
    Q_OBJECT
public:
    AvatarWidget(const QString &text, const QString &bgColor = "#0284C7", int size = 42, QWidget *parent = nullptr)
        : QWidget(parent), m_text(text), m_bgColor(bgColor), m_size(size) {
        setFixedSize(size, size);
    }

    void setStatus(UserStatus status, bool show = true) {
        m_showStatus = show;
        m_status = status;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        // Рисуем кружок аватара
        p.setBrush(QColor(m_bgColor));
        p.setPen(Qt::NoPen);
        p.drawEllipse(0, 0, m_size, m_size);

        // Буква в центре
        p.setPen(Qt::white);
        QFont f = p.font();
        f.setPixelSize(m_size * 0.42);
        f.setBold(true);
        p.setFont(f);
        p.drawText(rect(), Qt::AlignCenter, m_text);

        // Индикатор онлайн/офлайн статуса в углу
        if (m_showStatus) {
            int dotSize = 11;
            int dotX = m_size - dotSize - 1;
            int dotY = m_size - dotSize - 1;

            QColor statusColor = (m_status == UserStatus::Online) ? QColor("#10B981")
                               : (m_status == UserStatus::Away)   ? QColor("#F59E0B")
                                                                   : QColor("#64748B");
            // Обводка вокруг точки статуса под цвет фона
            p.setBrush(QColor("#0F131D"));
            p.setPen(Qt::NoPen);
            p.drawEllipse(dotX - 2, dotY - 2, dotSize + 4, dotSize + 4);

            p.setBrush(statusColor);
            p.drawEllipse(dotX, dotY, dotSize, dotSize);
        }
    }

private:
    QString m_text;
    QString m_bgColor;
    int m_size;
    bool m_showStatus = false;
    UserStatus m_status = UserStatus::Offline;
};

class ChatListItemWidget : public QWidget {
    Q_OBJECT
public:
    explicit ChatListItemWidget(const ChatItem &chat, QWidget *parent = nullptr)
        : QWidget(parent), m_chat(chat) {
        setupUI();
    }

private:
    ChatItem m_chat;

    void setupUI() {
        auto *mainLayout = new QHBoxLayout(this);
        mainLayout->setContentsMargins(8, 8, 8, 8);
        mainLayout->setSpacing(12);

        QString avatarColor = "#3B82F6";
        if (m_chat.type == ChatType::Broadcast) avatarColor = "#8B5CF6";
        else if (m_chat.type == ChatType::Group) avatarColor = "#EC4899";
        else if (m_chat.status == UserStatus::Online) avatarColor = "#0284C7";

        auto *avatar = new AvatarWidget(m_chat.avatarLetter, avatarColor, 44, this);
        if (m_chat.type == ChatType::Direct) {
            avatar->setStatus(m_chat.status, true);
        }
        mainLayout->addWidget(avatar);

        // Центральная колонка (Заголовок, последнее сообщение)
        auto *centerLayout = new QVBoxLayout();
        centerLayout->setSpacing(3);

        auto *titleRow = new QHBoxLayout();
        auto *titleLabel = new QLabel(m_chat.title, this);
        titleLabel->setStyleSheet("font-weight: 600; font-size: 14px; color: #F1F5F9;");
        titleRow->addWidget(titleLabel);

        if (m_chat.type == ChatType::Broadcast) {
            auto *badge = new QLabel("ВСЕМ", this);
            badge->setStyleSheet("background-color: #6D28D9; color: white; border-radius: 4px; padding: 1px 5px; font-size: 10px; font-weight: bold;");
            titleRow->addWidget(badge);
        } else if (m_chat.type == ChatType::Group) {
            auto *badge = new QLabel("ГРУППА", this);
            badge->setStyleSheet("background-color: #BE185D; color: white; border-radius: 4px; padding: 1px 5px; font-size: 10px; font-weight: bold;");
            titleRow->addWidget(badge);
        }

        titleRow->addStretch();

        auto *timeLabel = new QLabel(m_chat.lastTime, this);
        timeLabel->setStyleSheet("font-size: 11px; color: #64748B;");
        titleRow->addWidget(timeLabel);

        centerLayout->addLayout(titleRow);

        auto *subRow = new QHBoxLayout();
        auto *lastMsgLabel = new QLabel(m_chat.lastMessage, this);
        lastMsgLabel->setStyleSheet("font-size: 12px; color: #94A3B8;");
        lastMsgLabel->setTextInteractionFlags(Qt::NoTextInteraction);
        subRow->addWidget(lastMsgLabel);
        subRow->addStretch();

        if (m_chat.unreadCount > 0) {
            auto *unreadBadge = new QLabel(QString::number(m_chat.unreadCount), this);
            unreadBadge->setStyleSheet("background-color: #0284C7; color: white; border-radius: 9px; padding: 1px 6px; font-size: 11px; font-weight: bold; min-width: 14px;");
            unreadBadge->setAlignment(Qt::AlignCenter);
            subRow->addWidget(unreadBadge);
        }

        centerLayout->addLayout(subRow);

        mainLayout->addLayout(centerLayout);
    }
};

