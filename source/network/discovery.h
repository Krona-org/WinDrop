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
    /// @param deviceAlias Отображаемое имя текущего устройства
    /// @param myIp Локальный IP-адрес текущего устройства
    /// @param myPort Порт, на котором устройство принимает входящие подключения
    /// @param myDeviceId Уникальный идентификатор устройства для протокола
    /// @param myPublicKey Публичный ключ Ed25519 дял подтверждения подлинности
    /// @param myPrivateKey Приватный ключ Ed25519 для подписи исходящих маяков
    void start(const QString &deviceAlias, const QString &myIp, int myPort, const QString &myDeviceId = {},
               const QByteArray &myPublicKey = {}, const QByteArray &myPrivateKey = {});

    /// @brief Останавливает сервис обнаружения устройств
    /// @details Останавливает таймеры рассылки и очистки,
    /// закрывает UDP-сокет и очищает список найденных узлов
    void stop();

    /// @brief Немедленно отправляет UDP-маяк о текущем устройстве
    /// @details Отправляет пакет на 255.255.255.255, broadcast-адреса всех
    /// активных IPv4-интерфейсов и напрямую (unicast) уже обнаруженным узлам
    void sendBeaconNow();

  signals:
    /// @brief Сигнал об изменении списка обнаруженных устройств в сети
    /// @param devices Актуальный список доступных устройств
    void devicesUpdated(const std::vector<DeviceItem> &devices);

  private slots:
    /// @brief Обрабатывает входящие UDP-датаграммы с маяками других устройств
    /// @details Разбирает пакеты WINDROP2 (проверяет подпись Ed25519)
    void onReadyRead();

    /// @brief Удаляет неактивные устройства по таймауту
    /// @details Вызывается по таймеру m_pruneTimer (раз в 2 секунды); удаляет узлы,
    /// от которых не было маяков дольше 7 секунд, и при изменениях вызывает notifyDevices()
    void onPruneExpired();

  private:
    bool m_running = false;    ///< Флаг активного состояния сервиса обнаружения
    QString m_deviceAlias;     ///< Отображаемое имя
    QString m_myIp;            ///< Локальнй IP-адрес
    int m_myPort = 8000;       ///< Порт входящих подключений
    QString m_myDeviceId;      ///< Уникальный идентификатор
    QByteArray m_myPublicKey;  ///< Публичный ключ Ed25519
    QByteArray m_myPrivateKey; ///< Приватный ключ Ed25519

    QUdpSocket *m_socket = nullptr;  ///< UDP-сокет для приёма и рассылки маяков
    QTimer *m_beaconTimer = nullptr; ///< Таймер периодической рассылки маяков (2 сек)
    QTimer *m_pruneTimer = nullptr;  ///< Таймер очистки устаревших узлов (2 сек)

    /// @brief Запись об обнаружении устройства и  времени его последнего отклика
    struct DiscoveredNode {
        DeviceItem item;       ///< Информация об обнаруженном устройстве
        qint64 lastSeenMs = 0; ///< Время последнего маяка
    };

    /// @brief Карта активных узлов (ключ — deviceId или "ip:port")
    std::map<QString, DiscoveredNode> m_nodes;

    /// @brief Формирует подписанный пакет UDP-маяка WINDROP2
    /// @details Возвращат пустой QByteArray, если не заданы deviceId или ключи Ed25519
    /// @return Сериализованный пакет маяка в формате UTF-8
    QByteArray buildBeaconPacket() const;

    /// @brief Собирает список устройств из m_nodes и спускает сигнал devicesUpdated()
    void notifyDevices();
};

} // namespace WinDrop::Net
