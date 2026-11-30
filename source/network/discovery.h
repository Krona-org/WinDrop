#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUdpSocket>
#include <map>
#include <vector>

#include "localsendmodels.h"

/*
 * discovery.h объявляет сервис DiscoveryService, который отвечает за
 * автоматическое обнаружение других устройств WinDrop в локальной сети по UDP
 * (порт 8088).
 */

namespace WinDrop::Net {

/// @brief Порт для обнаружения себе подобных
constexpr int DISCOVERY_PORT = 8088;

/// @brief Сервис обнаружения устройств в ЛВС
class DiscoveryService : public QObject {
    Q_OBJECT

  public:
    /// @brief Базовый конструктор, который заапускает таймер сигналов обнаружения устройства
    explicit DiscoveryService(QObject *parent = nullptr);

    ~DiscoveryService() override;

    /// @brief Метод, который запускает сервис обнаружения
    /// @details Привязывает UDP-сокет к порту DISCOVERY_PORT, запускает таймеры рассылки маяков и
    /// очистки устаревших узлов, а так же сразу отправляет первый маяк
    /// @param deviceAlias description
    void start(const QString &deviceAlias, const QString &myIp, int myPort, const QString &myDeviceId = {},
               const QByteArray &myPublicKey = {}, const QByteArray &myPrivateKey = {});

    void stop();
    void sendBeaconNow();

  signals:
    void devicesUpdated(const std::vector<DeviceItem> &devices);

  private slots:
    void onReadyRead();
    void onPruneExpired();

  private:
    bool m_running = false;
    QString m_deviceAlias;
    QString m_myIp;
    int m_myPort = 8000;
    QString m_myDeviceId;
    QByteArray m_myPublicKey;
    QByteArray m_myPrivateKey;

    QUdpSocket *m_socket = nullptr;
    QTimer *m_beaconTimer = nullptr;
    QTimer *m_pruneTimer = nullptr;

    struct DiscoveredNode {
        DeviceItem item;
        qint64 lastSeenMs = 0;
    };

    std::map<QString, DiscoveredNode> m_nodes;

    QByteArray buildBeaconPacket() const;
    void notifyDevices();
};

} // namespace WinDrop::Net
