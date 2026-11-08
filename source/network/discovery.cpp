#include "discovery.h"
#include <QDateTime>
#include <QDebug>

namespace WinDrop::Net {

DiscoveryService::DiscoveryService(QObject *parent)
    : QObject(parent)
{
    InitializeCriticalSection(&m_lock);
}

DiscoveryService::~DiscoveryService()
{
    stop();
    DeleteCriticalSection(&m_lock);
}

void DiscoveryService::start(const QString &deviceAlias, const QString &myIp, int myPort)
{
    if (m_running.load()) return;

    m_deviceAlias = deviceAlias;
    m_myIp = myIp;
    m_myPort = myPort;
    m_running.store(true);

    m_beaconThread = std::thread(&DiscoveryService::beaconLoop, this);
    m_listenThread = std::thread(&DiscoveryService::listenLoop, this);
}

void DiscoveryService::stop()
{
    if (!m_running.load()) return;
    m_running.store(false);

    if (m_beaconThread.joinable()) m_beaconThread.join();
    if (m_listenThread.joinable()) m_listenThread.join();

    EnterCriticalSection(&m_lock);
    m_nodes.clear();
    LeaveCriticalSection(&m_lock);
}

void DiscoveryService::sendBeaconNow()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s != INVALID_SOCKET) {
        int bcast = 1;
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&bcast), sizeof(bcast));

        QString msg = QString("WINDROP|%1|%2|%3|Windows|💻")
            .arg(m_deviceAlias, m_myIp).arg(m_myPort);
        QByteArray data = msg.toUtf8();

        sockaddr_in dest{};
        dest.sin_family = AF_INET;
        dest.sin_port = htons(static_cast<u_short>(DISCOVERY_PORT));
        dest.sin_addr.s_addr = INADDR_BROADCAST;

        sendto(s, data.constData(), data.size(), 0, reinterpret_cast<sockaddr*>(&dest), sizeof(dest));
        closesocket(s);
    }
    WSACleanup();
}

void DiscoveryService::beaconLoop()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        WSACleanup();
        return;
    }

    int bcast = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&bcast), sizeof(bcast));

    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(static_cast<u_short>(DISCOVERY_PORT));
    dest.sin_addr.s_addr = INADDR_BROADCAST;

    while (m_running.load()) {
        QString msg = QString("WINDROP|%1|%2|%3|Windows|💻")
            .arg(m_deviceAlias, m_myIp).arg(m_myPort);
        QByteArray data = msg.toUtf8();

        sendto(s, data.constData(), data.size(), 0, reinterpret_cast<sockaddr*>(&dest), sizeof(dest));

        // Спим 2 секунды (с частыми проверками на выход)
        for (int i = 0; i < 20 && m_running.load(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    closesocket(s);
    WSACleanup();
}

void DiscoveryService::listenLoop()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        WSACleanup();
        return;
    }

    int reuse = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    // Таймаут на recvfrom, чтобы цикл не зависал при закрытии программы
    DWORD timeoutMs = 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

    sockaddr_in bindAddr{};
    bindAddr.sin_family = AF_INET;
    bindAddr.sin_port = htons(static_cast<u_short>(DISCOVERY_PORT));
    bindAddr.sin_addr.s_addr = INADDR_ANY;

    if (bind(s, reinterpret_cast<sockaddr*>(&bindAddr), sizeof(bindAddr)) == SOCKET_ERROR) {
        closesocket(s);
        WSACleanup();
        return;
    }

    char buffer[1024];

    while (m_running.load()) {
        sockaddr_in senderAddr{};
        int senderLen = sizeof(senderAddr);

        int bytes = recvfrom(s, buffer, sizeof(buffer) - 1, 0, reinterpret_cast<sockaddr*>(&senderAddr), &senderLen);
        if (bytes > 0) {
            buffer[bytes] = '\0';
            QString raw = QString::fromUtf8(buffer, bytes);

            if (raw.startsWith("WINDROP|")) {
                QStringList parts = raw.split('|');
                if (parts.size() >= 6) {
                    QString alias = parts[1];
                    QString ip = parts[2];
                    int port = parts[3].toInt();
                    QString osType = parts[4];
                    QString icon = parts[5];

                    // Игнорируем свои собственные широковещательные пакеты
                    bool isSelf = (ip == m_myIp && port == m_myPort);

                    if (!isSelf) {
                        QString key = QString("%1:%2").arg(ip).arg(port);
                        qint64 now = QDateTime::currentMSecsSinceEpoch();

                        EnterCriticalSection(&m_lock);
                        DeviceItem item;
                        item.id = key;
                        item.alias = alias;
                        item.ip = ip;
                        item.deviceType = QString("%1 • порт %2").arg(osType).arg(port);
                        item.icon = icon;
                        item.isOnline = true;
                        item.isSelected = false;

                        m_nodes[key] = { item, now };
                        LeaveCriticalSection(&m_lock);

                        notifyDevices();
                    }
                }
            }
        }

        // Удаление неактивных устройств (не присылавших маяк дольше 6 секунд)
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        bool changed = false;

        EnterCriticalSection(&m_lock);
        for (auto it = m_nodes.begin(); it != m_nodes.end(); ) {
            if (now - it->second.lastSeenMs > 6000) {
                it = m_nodes.erase(it);
                changed = true;
            } else {
                ++it;
            }
        }
        LeaveCriticalSection(&m_lock);

        if (changed) {
            notifyDevices();
        }
    }

    closesocket(s);
    WSACleanup();
}

void DiscoveryService::notifyDevices()
{
    std::vector<DeviceItem> result;
    EnterCriticalSection(&m_lock);
    result.reserve(m_nodes.size());
    for (const auto &pair : m_nodes) {
        result.push_back(pair.second.item);
    }
    LeaveCriticalSection(&m_lock);

    emit devicesUpdated(result);
}

} // namespace WinDrop::Net

