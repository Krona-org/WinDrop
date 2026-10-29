#pragma once
#include <QDialog>
#include <QTextEdit>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGraphicsDropShadowEffect>

class MessageInputDialog : public QDialog {
    Q_OBJECT
public:
    explicit MessageInputDialog(QWidget *parent = nullptr)
        : QDialog(parent) {
        setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedSize(480, 290);

        setupUI();
    }

    QString getMessageText() const {
        return m_textEdit ? m_textEdit->toPlainText().trimmed() : QString();
    }

private:
    QTextEdit *m_textEdit = nullptr;

    void setupUI() {
        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(14, 14, 14, 14);

        // Карточка окна в стиле Ultra-Modern Glassmorphism
        auto *card = new QWidget(this);
        card->setStyleSheet(
            "QWidget {"
            "  background-color: rgba(22, 28, 25, 0.94);"
            "  border-radius: 20px;"
            "  border: 1px solid rgba(255, 255, 255, 0.12);"
            "}"
        );

        // Мягкая рассеянная тень
        auto *shadow = new QGraphicsDropShadowEffect(card);
        shadow->setBlurRadius(32);
        shadow->setColor(QColor(0, 0, 0, 180));
        shadow->setOffset(0, 8);
        card->setGraphicsEffect(shadow);

        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(24, 22, 24, 20);
        cardLayout->setSpacing(14);

        // 1. Шапка модального окна (Заголовок слева, кнопка закрытия справа)
        auto *headerRow = new QHBoxLayout();
        auto *title = new QLabel("Новое сообщение", card);
        title->setStyleSheet(
            "font-size: 17px; font-weight: 700; color: #FFFFFF;"
            "font-family: 'Inter', sans-serif; border: none; background: transparent;"
        );
        headerRow->addWidget(title);
        headerRow->addStretch();

        auto *btnClose = new QPushButton("✕", card);
        btnClose->setFixedSize(28, 28);
        btnClose->setCursor(Qt::PointingHandCursor);
        btnClose->setStyleSheet(
            "QPushButton {"
            "  background: rgba(255, 255, 255, 0.05);"
            "  border: 1px solid rgba(255, 255, 255, 0.1);"
            "  border-radius: 14px;"
            "  color: #A89F95;"
            "  font-size: 13px;"
            "  font-weight: bold;"
            "}"
            "QPushButton:hover {"
            "  background: rgba(255, 255, 255, 0.12);"
            "  color: #FFFFFF;"
            "}"
        );
        connect(btnClose, &QPushButton::clicked, this, &QDialog::reject);
        headerRow->addWidget(btnClose);
        cardLayout->addLayout(headerRow);

        // 2. Современное многострочное поле ввода (Modern Input Box)
        m_textEdit = new QTextEdit(card);
        m_textEdit->setPlaceholderText("Напишите текст для отправки по локальной сети...");
        m_textEdit->setStyleSheet(
            "QTextEdit {"
            "  background-color: rgba(14, 18, 16, 0.85);"
            "  border: 1px solid rgba(255, 255, 255, 0.10);"
            "  border-radius: 12px;"
            "  padding: 12px 14px;"
            "  color: #EDE8E3;"
            "  font-size: 14px;"
            "  font-family: 'Inter', sans-serif;"
            "  selection-background-color: #F5A644;"
            "  selection-color: #1F1005;"
            "}"
            "QTextEdit:focus {"
            "  border: 1px solid rgba(245, 166, 68, 0.55);"
            "  background-color: rgba(18, 22, 20, 0.95);"
            "}"
        );
        cardLayout->addWidget(m_textEdit, 1);

        // 3. Нижняя панель действий (Счетчик символов / Кнопки)
        auto *bottomRow = new QHBoxLayout();
        bottomRow->setSpacing(12);

        auto *hintLabel = new QLabel("Shift+Enter для переноса", card);
        hintLabel->setStyleSheet("color: #7A7268; font-size: 11.5px; border: none; background: transparent;");
        bottomRow->addWidget(hintLabel);
        bottomRow->addStretch();

        auto *btnCancel = new QPushButton("Отмена", card);
        btnCancel->setCursor(Qt::PointingHandCursor);
        btnCancel->setStyleSheet(
            "QPushButton {"
            "  background: transparent;"
            "  border: 1px solid rgba(255, 255, 255, 0.12);"
            "  border-radius: 10px;"
            "  color: #D6CCC2;"
            "  font-size: 13px;"
            "  font-weight: 500;"
            "  padding: 7px 18px;"
            "}"
            "QPushButton:hover {"
            "  background: rgba(255, 255, 255, 0.08);"
            "  color: #FFFFFF;"
            "}"
        );
        connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
        bottomRow->addWidget(btnCancel);

        auto *btnConfirm = new QPushButton("Подтвердить", card);
        btnConfirm->setCursor(Qt::PointingHandCursor);
        btnConfirm->setStyleSheet(
            "QPushButton {"
            "  background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #F5A644, stop:1 #E06C2B);"
            "  color: #1F1005;"
            "  border: none;"
            "  border-radius: 10px;"
            "  padding: 8px 22px;"
            "  font-size: 13px;"
            "  font-weight: 700;"
            "}"
            "QPushButton:hover {"
            "  background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #FFB75E, stop:1 #ED7B38);"
            "}"
            "QPushButton:pressed {"
            "  background-color: #CC581A;"
            "}"
        );
        connect(btnConfirm, &QPushButton::clicked, this, &QDialog::accept);
        bottomRow->addWidget(btnConfirm);

        cardLayout->addLayout(bottomRow);
        root->addWidget(card);
    }
};
