#pragma once
#include <QWidget>
#include <QLabel>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QPainter>
#include "chatmodels.h"
#include "chatlistitemwidget.h"

class MessageBubbleWidget : public QWidget {
    Q_OBJECT
public:
    explicit MessageBubbleWidget(const MessageItem &msg, QWidget *parent = nullptr)
        : QWidget(parent), m_msg(msg) {
        setupUI();
    }

private:
    MessageItem m_msg;

    void setupUI() {
        auto *rootLayout = new QHBoxLayout(this);
        rootLayout->setContentsMargins(16, 4, 16, 4);

        if (m_msg.isOutgoing) {
            rootLayout->addStretch();
        } else {
            // Аватарка собеседника слева
            QString letter = m_msg.senderName.isEmpty() ? "U" : QString(m_msg.senderName.at(0).toUpper());
            auto *avatar = new AvatarWidget(letter, "#475569", 32, this);
            rootLayout->addWidget(avatar, 0, Qt::AlignBottom);
        }

        // Карточка сообщения
        auto *bubbleFrame = new QWidget(this);
        bubbleFrame->setObjectName("bubbleFrame");

        QString bgColor = m_msg.isOutgoing ? "#0369A1" : "#1E2638";
        QString textColor = "#F8FAFC";
        QString borderStyle = m_msg.isOutgoing ? "border: 1px solid #0284C7;" : "border: 1px solid #2B354D;";

        bubbleFrame->setStyleSheet(QString(
            "#bubbleFrame {"
            "  background-color: %1;"
            "  border-radius: 14px;"
            "  %2"
            "}"
        ).arg(bgColor, borderStyle));

        auto *bubbleLayout = new QVBoxLayout(bubbleFrame);
        bubbleLayout->setContentsMargins(12, 8, 12, 8);
        bubbleLayout->setSpacing(4);

        // Имя отправителя для входящих
        if (!m_msg.isOutgoing && !m_msg.senderName.isEmpty()) {
            auto *senderLabel = new QLabel(m_msg.senderName, bubbleFrame);
            senderLabel->setStyleSheet("font-size: 11px; font-weight: bold; color: #38BDF8;");
            bubbleLayout->addWidget(senderLabel);
        }

        // Контент сообщения
        if (m_msg.type == MessageType::Text) {
            auto *textLabel = new QLabel(m_msg.content, bubbleFrame);
            textLabel->setWordWrap(true);
            textLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
            textLabel->setStyleSheet("font-size: 13px; color: #F1F5F9; line-height: 1.4;");
            bubbleLayout->addWidget(textLabel);
        } 
        else if (m_msg.type == MessageType::File) {
            // Виджет передачи файла
            auto *fileBox = new QWidget(bubbleFrame);
            fileBox->setStyleSheet("background-color: rgba(0,0,0,0.25); border-radius: 8px; padding: 6px;");
            auto *fileLayout = new QHBoxLayout(fileBox);
            fileLayout->setContentsMargins(6, 6, 6, 6);

            auto *fileIcon = new QLabel("📄", fileBox);
            fileIcon->setStyleSheet("font-size: 24px;");
            fileLayout->addWidget(fileIcon);

            auto *fileInfoLayout = new QVBoxLayout();
            auto *fileName = new QLabel(m_msg.content, fileBox);
            fileName->setStyleSheet("font-weight: 600; font-size: 13px; color: #FFFFFF;");
            auto *fileSize = new QLabel(m_msg.extraInfo.isEmpty() ? "Файл для загрузки" : m_msg.extraInfo, fileBox);
            fileSize->setStyleSheet("font-size: 11px; color: #94A3B8;");
            fileInfoLayout->addWidget(fileName);
            fileInfoLayout->addWidget(fileSize);

            fileLayout->addLayout(fileInfoLayout);
            fileLayout->addSpacing(10);

            auto *btnDownload = new QPushButton("⬇ Скачать", fileBox);
            btnDownload->setCursor(Qt::PointingHandCursor);
            btnDownload->setStyleSheet(
                "QPushButton {"
                "  background-color: #0284C7; color: white; border: none; border-radius: 6px;"
                "  padding: 6px 12px; font-weight: bold; font-size: 11px;"
                "}"
                "QPushButton:hover { background-color: #0EA5E9; }"
            );
            fileLayout->addWidget(btnDownload);

            bubbleLayout->addWidget(fileBox);
        }
        else if (m_msg.type == MessageType::Image) {
            // Картинка
            auto *imgContainer = new QWidget(bubbleFrame);
            imgContainer->setStyleSheet("background-color: #171E2E; border-radius: 8px; padding: 8px;");
            auto *imgLayout = new QVBoxLayout(imgContainer);
            
            auto *imgPreview = new QLabel("🖼 [Графическое изображение]", imgContainer);
            imgPreview->setAlignment(Qt::AlignCenter);
            imgPreview->setFixedHeight(120);
            imgPreview->setStyleSheet("background-color: #0F1420; border: 1px dashed #38BDF8; border-radius: 6px; color: #38BDF8; font-weight: bold;");
            imgLayout->addWidget(imgPreview);

            auto *caption = new QLabel(m_msg.content, imgContainer);
            caption->setStyleSheet("font-size: 12px; color: #CBD5E1; margin-top: 4px;");
            imgLayout->addWidget(caption);

            bubbleLayout->addWidget(imgContainer);
        }
        else if (m_msg.type == MessageType::Audio) {
            // Аудиосообщение
            auto *audioBox = new QWidget(bubbleFrame);
            audioBox->setStyleSheet("background-color: rgba(0,0,0,0.25); border-radius: 8px; padding: 6px;");
            auto *audioLayout = new QHBoxLayout(audioBox);
            audioLayout->setContentsMargins(6, 4, 6, 4);

            auto *playBtn = new QPushButton("▶", audioBox);
            playBtn->setFixedSize(32, 32);
            playBtn->setCursor(Qt::PointingHandCursor);
            playBtn->setStyleSheet("background-color: #0284C7; border-radius: 16px; color: white; font-size: 13px; font-weight: bold;");
            audioLayout->addWidget(playBtn);

            auto *waveLabel = new QLabel(" ılılllı|l|l|llı|lı  0:42", audioBox);
            waveLabel->setStyleSheet("color: #38BDF8; font-size: 14px; font-weight: bold; letter-spacing: 2px;");
            audioLayout->addWidget(waveLabel);

            bubbleLayout->addWidget(audioBox);
        }

        // Нижняя строка времени и статуса
        auto *metaRow = new QHBoxLayout();
        metaRow->addStretch();

        auto *timeLabel = new QLabel(m_msg.time, bubbleFrame);
        timeLabel->setStyleSheet("font-size: 10px; color: rgba(255, 255, 255, 0.65);");
        metaRow->addWidget(timeLabel);

        if (m_msg.isOutgoing) {
            auto *checkLabel = new QLabel("✓✓", bubbleFrame);
            checkLabel->setStyleSheet("font-size: 10px; color: #38BDF8; font-weight: bold; margin-left: 2px;");
            metaRow->addWidget(checkLabel);
        }

        bubbleLayout->addLayout(metaRow);

        rootLayout->addWidget(bubbleFrame);

        if (!m_msg.isOutgoing) {
            rootLayout->addStretch();
        }
    }
};

