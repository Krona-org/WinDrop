#include "discovery.h"
#include "audit.h"
#include "cryptoengine.h"

#include <QDateTime>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QNetworkInterface>

namespace WinDrop::Net {

DiscoveryService::DiscoveryService(QObject *parent) : QObject(parent) {
    m_socket = new QUdpSocket(this); ///< Устанавляваем сокет на  UDP соединнение
    connect(m_socket, &QUdpSocket::readyRead, this, &DiscoveryService::onReadyRead);

    /// @details Каждые 2 секунды отправляет по UDP покет с данными нашего устройства,
    //  чтобы другие устройства в сети знали что мы онлайн
    m_beaconTimer = new QTimer(this);
    m_beaconTimer->setInterval(2000); ///< устанавливаем интервал отправки в 2 секунды
    connect(m_beaconTimer, &QTimer::timeout, this, &DiscoveryService::sendBeaconNow);

    /// @details Каждые 2 секунды проверяет карту m_nodes и удаляет устройства,
    //  от которых не приходило маяков дольше 7 секунд
    m_pruneTimer = new QTimer(this);
    m_pruneTimer->setInterval(2000);
    connect(m_pruneTimer, &QTimer::timeout, this, &DiscoveryService::onPruneExpired);
}

DiscoveryService::~DiscoveryService() {
    stop();
}

void DiscoveryService::start(const QString &deviceAlias, const QString &myIp, int myPort, const QString &myDeviceId,
                             const QByteArray &myPublicKey, const QByteArray &myPrivateKey) {
    if (m_running)
        stop();

    m_deviceAlias = deviceAlias;
    m_myIp = myIp;
    m_myPort = myPort;
    m_myDeviceId = myDeviceId;
    m_myPublicKey = myPublicKey;
    m_myPrivateKey = myPrivateKey;

    m_socket->bind(QHostAddress::AnyIPv4, static_cast<quint16>(DISCOVERY_PORT),
                   QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);

    m_running = true;
    m_beaconTimer->start();
    m_pruneTimer->start();
    sendBeaconNow();
}

void DiscoveryService::stop() {
    if (!m_running)
        return;
    m_running = false;
    m_beaconTimer->stop();
    m_pruneTimer->stop();
    m_socket->close();
    m_nodes.clear();
}

QByteArray DiscoveryService::buildBeaconPacket() const {
    QString safeAlias = m_deviceAlias;
    safeAlias.replace('|', ' ');

#ifdef Q_OS_ANDROID
    const QString osLabel = QStringLiteral("Android");
    const QString iconLabel = QStringLiteral("Phone");
#else
    const QString osLabel = QStringLiteral("Windows");
    const QString iconLabel = QStringLiteral("PC");
#endif

    if (!m_myDeviceId.isEmpty() && !m_myPublicKey.isEmpty() && !m_myPrivateKey.isEmpty()) {
        const QString pubB64 =
            QString::fromLatin1(m_myPublicKey.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
        const qint64 ts = QDateTime::currentSecsSinceEpoch();

        const QString core = QStringLiteral("WINDROP2|%1|%2|%3|%4|%5|%6|%7|%8")
                                 .arg(safeAlias, m_myIp)
                                 .arg(m_myPort)
                                 .arg(osLabel, iconLabel, m_myDeviceId, pubB64)
                                 .arg(ts);
        const QByteArray coreUtf8 = core.toUtf8();
        const QByteArray sig = WinDrop::Security::CryptoEngine::signData(m_myPrivateKey, coreUtf8);
        const QByteArray sigB64 = sig.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);

        return coreUtf8 + "|" + sigB64;
    }

    const QString legacy =
        QStringLiteral("WINDROP|%1|%2|%3|%4|%5").arg(safeAlias, m_myIp).arg(m_myPort).arg(osLabel, iconLabel);
    return legacy.toUtf8();
}

void DiscoveryService::sendBeaconNow() {
    if (!m_running)
        return;

    const QByteArray data = buildBeaconPacket();
    const quint16 port = static_cast<quint16>(DISCOVERY_PORT);

    // 1. Общий широковещательный адрес 255.255.255.255
    m_socket->writeDatagram(data, QHostAddress::Broadcast, port);

    // 2. Широковещательные адреса подсетей всех активных Wi-Fi/Ethernet
    // интерфейсов (важно для Windows <-> Android!)
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp) || !(iface.flags() & QNetworkInterface::IsRunning) ||
            (iface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const auto &entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.broadcast().isNull()) {
                m_socket->writeDatagram(data, entry.broadcast(), port);
            }
        }
    }

    // 3. Прямая unicast-отправка всем уже обнаруженным узлам (обходит блокировку
    // broadcast роутером/Android/VPN)
    for (const auto &pair : m_nodes) {
        const QHostAddress peerAddr(pair.second.item.ip);
        if (!peerAddr.isNull() && peerAddr.protocol() == QAbstractSocket::IPv4Protocol) {
            m_socket->writeDatagram(data, peerAddr, port);
        }
    }
}

void DiscoveryService::onReadyRead() {
    while (m_socket->hasPendingDatagrams()) {
        const QNetworkDatagram dgram = m_socket->receiveDatagram();
        const QByteArray rawBytes = dgram.data();
        if (rawBytes.isEmpty())
            continue;

        const QString raw = QString::fromUtf8(rawBytes);

        QString senderIp = dgram.senderAddress().toString();
        if (senderIp.startsWith(QStringLiteral("::ffff:")))
            senderIp = senderIp.mid(7);
        const bool hasValidSenderIp =
            !senderIp.isEmpty() && senderIp != QStringLiteral("127.0.0.1") && senderIp != QStringLiteral("0.0.0.0");

        if (raw.startsWith(QStringLiteral("WINDROP2|"))) {
            const int lastPipe = rawBytes.lastIndexOf('|');
            if (lastPipe <= 0)
                continue;

            const QByteArray coreBytes = rawBytes.left(lastPipe);
            const QByteArray sigB64 = rawBytes.mid(lastPipe + 1);
            const QStringList parts = QString::fromUtf8(coreBytes).split('|');
            if (parts.size() < 9)
                continue;

            const QString alias = parts[1];
            const QString ip = hasValidSenderIp ? senderIp : parts[2];
            const int port = parts[3].toInt();
            const QString osType = parts[4];
            const QString icon = parts[5];
            const QString peerDeviceId = parts[6];
            const QByteArray pubKey = QByteArray::fromBase64(parts[7].toLatin1(), QByteArray::Base64UrlEncoding);
            const QByteArray sig = QByteArray::fromBase64(sigB64, QByteArray::Base64UrlEncoding);

            const bool isSelf =
                (!m_myDeviceId.isEmpty() && peerDeviceId == m_myDeviceId) || (ip == m_myIp && port == m_myPort);
            if (isSelf || pubKey.isEmpty())
                continue;

            const QString derivedId = WinDrop::Security::CryptoEngine::deriveDeviceId(pubKey);
            const bool sigOk =
                (derivedId == peerDeviceId) && WinDrop::Security::CryptoEngine::verifySignature(pubKey, coreBytes, sig);

            if (sigOk) {
                const QString nodeKey =
                    !peerDeviceId.isEmpty() ? peerDeviceId : QStringLiteral("%1:%2").arg(ip).arg(port);
                const qint64 now = QDateTime::currentMSecsSinceEpoch();
                const bool isNewNode = (m_nodes.find(nodeKey) == m_nodes.end());

                DeviceItem item;
                item.id = QStringLiteral("%1:%2").arg(ip).arg(port);
                item.alias = alias;
                item.ip = ip;
                item.deviceType = osType;
                item.icon = icon;
                item.isOnline = true;
                item.isSelected = false;
                item.deviceId = peerDeviceId;
                item.publicKey = pubKey;
                item.signatureVerified = true;

                m_nodes[nodeKey] = {item, now};

                if (isNewNode) {
                    // Сразу отвечаем новому узлу напрямую (unicast), чтобы он увидел нас
                    // даже без broadcast
                    const QHostAddress peerAddr(ip);
                    if (!peerAddr.isNull()) {
                        m_socket->writeDatagram(buildBeaconPacket(), peerAddr, static_cast<quint16>(DISCOVERY_PORT));
                    }
                    WinDrop::Audit::AuditLogger::instance().log(
                        QStringLiteral("NETWORK"), QStringLiteral("INFO"), ip,
                        QStringLiteral("Обнаружен подписанный узел «%1» (%2, %3)").arg(alias, peerDeviceId, osType));
                }

                notifyDevices();
            } else {
                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("AUTH"), QStringLiteral("WARN"), ip,
                    QStringLiteral("Отброшен UDP-маяк с невалидной подписью Ed25519 (заявлен %1)").arg(peerDeviceId));
            }
        } else if (raw.startsWith(QStringLiteral("WINDROP|"))) {
            const QStringList parts = raw.split('|');
            if (parts.size() < 6)
                continue;

            const QString alias = parts[1];
            const QString ip = hasValidSenderIp ? senderIp : parts[2];
            const int port = parts[3].toInt();
            const QString osType = parts[4];
            const QString icon = parts[5];

            const bool isSelf = (ip == m_myIp && port == m_myPort);
            if (isSelf)
                continue;

            const QString key = QStringLiteral("%1:%2").arg(ip).arg(port);
            const qint64 now = QDateTime::currentMSecsSinceEpoch();

            DeviceItem item;
            item.id = key;
            item.alias = alias;
            item.ip = ip;
            item.deviceType = osType;
            item.icon = icon;
            item.isOnline = true;
            item.isSelected = false;
            item.signatureVerified = false;

            m_nodes[key] = {item, now};
            notifyDevices();
        }
    }
}

void DiscoveryService::onPruneExpired() {
    if (!m_running)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool changed = false;

    for (auto it = m_nodes.begin(); it != m_nodes.end();) {
        if (now - it->second.lastSeenMs > 7000) {
            it = m_nodes.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }

    if (changed) {
        notifyDevices();
    }
}

void DiscoveryService::notifyDevices() {
    std::vector<DeviceItem> result;
    result.reserve(m_nodes.size());
    for (const auto &pair : m_nodes) {
        result.push_back(pair.second.item);
    }
    emit devicesUpdated(result);
}

} // namespace WinDrop::Net
