#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUdpSocket>
#include <map>
#include <vector>

#include "localsendmodels.h"

namespace WinDrop::Net {

constexpr int DISCOVERY_PORT = 8088;

class DiscoveryService : public QObject {
    Q_OBJECT

public:
    explicit DiscoveryService(QObject *parent = nullptr);
    ~DiscoveryService() override;

    void start(const QString &deviceAlias,
               const QString &myIp,
               int myPort,
               const QString &myDeviceId = {},
               const QByteArray &myPublicKey = {},
               const QByteArray &myPrivateKey = {});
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
