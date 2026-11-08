#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <QObject>
#include <QString>
#include <QDateTime>
#include <thread>
#include <atomic>
#include <vector>
#include <map>

#include "localsendmodels.h"

namespace WinDrop::Net {

constexpr int DISCOVERY_PORT = 8088;

class DiscoveryService : public QObject {
    Q_OBJECT

public:
    explicit DiscoveryService(QObject *parent = nullptr);
    ~DiscoveryService() override;

    void start(const QString &deviceAlias, const QString &myIp, int myPort);
    void stop();
    void sendBeaconNow();

signals:
    void devicesUpdated(const std::vector<DeviceItem> &devices);

private:
    std::atomic<bool> m_running{false};
    QString m_deviceAlias;
    QString m_myIp;
    int m_myPort = 8000;

    std::thread m_beaconThread;
    std::thread m_listenThread;

    struct DiscoveredNode {
        DeviceItem item;
        qint64 lastSeenMs = 0;
    };

    CRITICAL_SECTION m_lock;
    std::map<QString, DiscoveredNode> m_nodes;

    void beaconLoop();
    void listenLoop();
    void notifyDevices();
};

} // namespace WinDrop::Net

