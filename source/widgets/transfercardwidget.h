#pragma once
#include <QFrame>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTimer>
#include <QIcon>
#include "localsendtheme.h"

class TransferCardWidget : public QFrame {
    Q_OBJECT
public:
    explicit TransferCardWidget(QWidget *parent = nullptr)
        : QFrame(parent) {
        setObjectName("transferCard");
        hide();
        setupUI();

        m_progressTimer = new QTimer(this);
        connect(m_progressTimer, &QTimer::timeout, this, &TransferCardWidget::onProgressStep);
    }

    void startTransfer(const QString &deviceName, const QString &payloadName, const QString &payloadSize) {
        m_deviceName = deviceName;
        m_payloadName = payloadName;
        m_payloadSize = payloadSize;
        m_progress = 0;

        m_titleLabel->setText(QString("Передача на %1").arg(deviceName));
        m_fileLabel->setText(QString("%1 (%2)").arg(payloadName, payloadSize));
        m_progressBar->setValue(0);
        m_statsLabel->setText("0% • Подключение...");
        m_btnCancel->setText("Отмена");
        m_btnCancel->setEnabled(true);

        show();
        m_progressTimer->start(40); // 25 fps updates
    }

    void startTransferReal(const QString &deviceName, const QString &payloadName, const QString &payloadSize) {
        if (m_progressTimer->isActive()) m_progressTimer->stop();
        m_deviceName = deviceName;
        m_payloadName = payloadName;
        m_payloadSize = payloadSize;
        m_progress = 0;

        m_titleLabel->setText(QString("Передача на %1").arg(deviceName));
        m_fileLabel->setText(QString("%1 (%2)").arg(payloadName, payloadSize));
        m_progressBar->setValue(0);
        m_statsLabel->setText("0% • Подключение к сокету...");
        m_btnCancel->setText("Отмена");
        m_btnCancel->setEnabled(true);

        show();
    }

    void updateRealProgress(uint64_t sent, uint64_t total) {
        if (m_progressTimer->isActive()) m_progressTimer->stop();
        if (total == 0) return;
        int percent = static_cast<int>((sent * 100) / total);
        m_progressBar->setValue(percent);
        double mbSent = sent / (1024.0 * 1024.0);
        double mbTotal = total / (1024.0 * 1024.0);
        m_statsLabel->setText(QString("%1% • %2 / %3 МБ")
            .arg(percent)
            .arg(mbSent, 0, 'f', 2)
            .arg(mbTotal, 0, 'f', 2));
    }

    void finishRealTransfer() {
        if (m_progressTimer->isActive()) m_progressTimer->stop();
        m_progressBar->setValue(100);
        m_statsLabel->setText("✓ Успешно отправлено!");
        m_statsLabel->setStyleSheet("font-size: 12px; color: #74D4C0; font-weight: 600;");
        m_btnCancel->setText("Закрыть");
        emit transferFinished();
    }

    void cancelTransfer() {
        m_progressTimer->stop();
        hide();
        emit transferCancelled();
    }

signals:
    void transferFinished();
    void transferCancelled();

private slots:
    void onProgressStep() {
        m_progress += 2;
        if (m_progress > 100) m_progress = 100;

        m_progressBar->setValue(m_progress);

        double speed = 12.0 + (m_progress % 5) * 1.5;
        if (m_progress < 100) {
            int remainingSec = (100 - m_progress) / 25 + 1;
            m_statsLabel->setText(QString("%1% • %2 МБ/с • ~%3 сек.")
                .arg(m_progress)
                .arg(speed, 0, 'f', 1)
                .arg(remainingSec));
        } else {
            m_progressTimer->stop();
            m_statsLabel->setText("✓ Успешно отправлено!");
            m_statsLabel->setStyleSheet("font-size: 12px; color: #74D4C0; font-weight: 600;");
            m_btnCancel->setText("Закрыть");

            QTimer::singleShot(2500, this, [this]() {
                if (m_progress >= 100) {
                    hide();
                    emit transferFinished();
                }
            });
        }
    }

private:
    QString m_deviceName;
    QString m_payloadName;
    QString m_payloadSize;
    int m_progress = 0;
    QTimer *m_progressTimer = nullptr;

    QLabel *m_titleLabel = nullptr;
    QLabel *m_fileLabel = nullptr;
    QLabel *m_statsLabel = nullptr;
    QProgressBar *m_progressBar = nullptr;
    QPushButton *m_btnCancel = nullptr;

    void setupUI() {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(20, 16, 20, 16);
        layout->setSpacing(10);

        auto *topRow = new QHBoxLayout();
        m_titleLabel = new QLabel("Передача данных...", this);
        m_titleLabel->setStyleSheet("font-weight: 700; font-size: 14.5px; color: #FFFFFF;");
        topRow->addWidget(m_titleLabel);
        topRow->addStretch();

        m_btnCancel = new QPushButton("Отмена", this);
        m_btnCancel->setProperty("class", "textActionBtn");
        m_btnCancel->setCursor(Qt::PointingHandCursor);
        m_btnCancel->setFixedHeight(32);
        m_btnCancel->setStyleSheet(
            "QPushButton {"
            "  background: transparent;"
            "  border: 1px solid rgba(245, 166, 68, 0.45);"
            "  border-radius: 16px;"
            "  color: #F8B368;"
            "  font-size: 13px;"
            "  font-weight: 600;"
            "  padding: 0 18px;"
            "}"
            "QPushButton:hover {"
            "  background: rgba(245, 166, 68, 0.12);"
            "  border-color: rgba(245, 166, 68, 0.70);"
            "  color: #FFC98A;"
            "}"
        );
        connect(m_btnCancel, &QPushButton::clicked, this, &TransferCardWidget::cancelTransfer);
        topRow->addWidget(m_btnCancel);
        layout->addLayout(topRow);

        m_fileLabel = new QLabel(this);
        m_fileLabel->setStyleSheet("font-size: 13px; color: #D6CCC2;");
        layout->addWidget(m_fileLabel);

        m_progressBar = new QProgressBar(this);
        m_progressBar->setObjectName("transferProgressBar");
        m_progressBar->setRange(0, 100);
        m_progressBar->setValue(0);
        m_progressBar->setTextVisible(false);
        m_progressBar->setFixedHeight(10);
        layout->addWidget(m_progressBar);

        m_statsLabel = new QLabel("0%", this);
        m_statsLabel->setStyleSheet("font-size: 12px; color: #F8B368; font-weight: 500;");
        layout->addWidget(m_statsLabel);
    }
};
