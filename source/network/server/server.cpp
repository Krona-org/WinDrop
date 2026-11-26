#include "server.h"
#include "audit.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QStandardPaths>
#include <QTcpSocket>
#include <thread>
#include <vector>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace WinDrop::Net {

class Server::InternalTcpServer : public QTcpServer {
public:
    explicit InternalTcpServer(Server *owner)
        : QTcpServer(owner), m_owner(owner) {}

protected:
    void incomingConnection(qintptr socketDescriptor) override {
        if (!m_owner || !m_owner->isRunning()) return;
        std::thread([owner = m_owner, socketDescriptor]() {
            owner->handleClientDescriptor(socketDescriptor);
        }).detach();
    }

private:
    Server *m_owner = nullptr;
};

namespace {

bool receiveExact(QTcpSocket &sock, void *buffer, size_t length, const std::atomic<bool> &running) {
    size_t total = 0;
    char *ptr = static_cast<char *>(buffer);
    while (total < length && running.load()) {
        if (sock.bytesAvailable() == 0) {
            if (!sock.waitForReadyRead(3000)) {
                if (sock.state() != QAbstractSocket::ConnectedState) {
                    return false;
                }
                continue;
            }
        }
        const qint64 n = sock.read(ptr + total, static_cast<qint64>(length - total));
        if (n <= 0) {
            return false;
        }
        total += static_cast<size_t>(n);
    }
    return total == length;
}

bool sendAll(QTcpSocket &sock, const void *data, size_t length) {
    const char *ptr = static_cast<const char *>(data);
    size_t total = 0;
    while (total < length) {
        const qint64 n = sock.write(ptr + total, static_cast<qint64>(length - total));
        if (n <= 0) return false;
        total += static_cast<size_t>(n);
        if (!sock.waitForBytesWritten(5000)) return false;
    }
    return true;
}

} // namespace

Server::Server(QObject *parent)
    : QObject(parent)
{
#ifdef Q_OS_ANDROID
    m_downloadFolder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/incoming");
#else
    QString defaultDownloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (defaultDownloads.isEmpty()) {
        defaultDownloads = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/Downloads");
    }
    m_downloadFolder = defaultDownloads;
#endif
    m_tcpServer = new InternalTcpServer(this);
}

Server::~Server()
{
    stop();
}

bool Server::start(int port)
{
    if (m_isRunning.load()) {
        return true;
    }

    bool bound = false;
    for (int p = port; p <= port + 15; ++p) {
        if (m_tcpServer->listen(QHostAddress::AnyIPv4, static_cast<quint16>(p))) {
            m_port = p;
            bound = true;
            break;
        }
    }

    if (!bound) {
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("SERVER"), QStringLiteral("ERROR"),
            getLocalIpAddress(),
            QStringLiteral("Не удалось запустить TCP-сервер на портах %1..%2").arg(port).arg(port + 15));
        emit logMessage(QStringLiteral("Не удалось привязать сокет ни к одному порту диапазона"));
        return false;
    }

    m_isRunning.store(true);
    WinDrop::Audit::AuditLogger::instance().log(
        QStringLiteral("SERVER"), QStringLiteral("SUCCESS"),
        getLocalIpAddress(),
        QStringLiteral("TCP-сервер запущен на порту %1").arg(m_port));
    emit logMessage(QStringLiteral("Сервер запущен на порту %1").arg(m_port));
    return true;
}

void Server::stop()
{
    if (!m_isRunning.load()) {
        return;
    }

    m_isRunning.store(false);
    if (m_tcpServer && m_tcpServer->isListening()) {
        m_tcpServer->close();
    }

    WinDrop::Audit::AuditLogger::instance().log(
        QStringLiteral("SERVER"), QStringLiteral("INFO"),
        getLocalIpAddress(),
        QStringLiteral("TCP-сервер остановлен (порт %1)").arg(m_port));
    emit logMessage(QStringLiteral("Сервер остановлен"));
}

QString Server::getLocalIpAddress()
{
    const QList<QNetworkInterface> ifaces = QNetworkInterface::allInterfaces();
    QString fallback = QStringLiteral("127.0.0.1");

    for (const auto &iface : ifaces) {
        if (!(iface.flags() & QNetworkInterface::IsUp) ||
            !(iface.flags() & QNetworkInterface::IsRunning) ||
            (iface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        const QString name = iface.humanReadableName().toLower();
        if (name.contains("wsl") || name.contains("hyper-v") || name.contains("vethernet") ||
            name.contains("virtual") || name.contains("docker") || name.contains("rmnet")) {
            continue;
        }
        for (const auto &entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() == QAbstractSocket::IPv4Protocol && !addr.isLoopback()) {
                const QString str = addr.toString();
                if (str.startsWith("192.168.") || str.startsWith("10.")) {
                    return str;
                }
                if (!str.startsWith("172.") && !str.startsWith("169.254.")) {
                    fallback = str;
                }
            }
        }
    }
    return fallback;
}

void Server::handleClientDescriptor(qintptr socketDescriptor)
{
    QTcpSocket socket;
    if (!socket.setSocketDescriptor(socketDescriptor)) {
        return;
    }

    QString clientIp = socket.peerAddress().toString();
    if (clientIp.startsWith(QStringLiteral("::ffff:"))) {
        clientIp = clientIp.mid(7);
    }

    emit clientConnected(clientIp);
    WinDrop::Audit::AuditLogger::instance().log(
        QStringLiteral("NETWORK"), QStringLiteral("INFO"),
        clientIp, QStringLiteral("Входящее TCP-подключение клиента"));

    QFile targetFile;
    uint64_t expectedFileSize = 0;
    uint64_t currentReceivedBytes = 0;
    QString currentFileName;
    QString currentSenderName;
    QString currentSenderDeviceId;
    QString currentTargetPath;

    while (m_isRunning.load() && socket.state() == QAbstractSocket::ConnectedState) {
        PacketHeader header{};
        if (!receiveExact(socket, &header, sizeof(header), m_isRunning)) {
            break;
        }

        if (header.magic != PROTOCOL_MAGIC) {
            break;
        }

        std::vector<uint8_t> payload(header.payloadSize);
        if (header.payloadSize > 0) {
            if (!receiveExact(socket, payload.data(), payload.size(), m_isRunning)) {
                break;
            }
        }

        if (header.type == PacketType::FileSendRequest) {
            if (payload.size() >= sizeof(FileInfoPayload) - 24) {
                FileInfoPayload info{};
                std::memcpy(&info, payload.data(), std::min(payload.size(), sizeof(info)));

                currentFileName = QFileInfo(QString::fromUtf8(info.fileName)).fileName();
                if (currentFileName.isEmpty()) currentFileName = QStringLiteral("received_file");
                expectedFileSize = info.fileSize;
                currentReceivedBytes = 0;
                currentSenderName = QString::fromUtf8(info.senderName);
                currentSenderDeviceId = QString::fromUtf8(info.senderDeviceId);
                const QString &sender = currentSenderName;

                bool accepted = true;
                if (!m_quickSave && m_confirmCallback) {
                    accepted = m_confirmCallback(currentFileName, expectedFileSize, sender, clientIp, currentSenderDeviceId);
                }

                Packet resp(PacketType::FileSendResponse);
                resp.header.reserved = accepted ? 1 : 0;
                auto respBytes = resp.serialize();
                sendAll(socket, respBytes.data(), respBytes.size());

                if (!accepted) {
                    WinDrop::Audit::AuditLogger::instance().log(
                        QStringLiteral("TRANSFER"), QStringLiteral("WARN"),
                        clientIp,
                        QStringLiteral("Отклонён входящий файл «%1» от %2 (%3 байт)")
                            .arg(currentFileName, sender).arg(expectedFileSize));
                    break;
                }

                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("TRANSFER"), QStringLiteral("INFO"),
                    clientIp,
                    QStringLiteral("Приём файла «%1» от %2 (%3 байт, %4)")
                        .arg(currentFileName, sender).arg(expectedFileSize)
                        .arg(m_quickSave ? QStringLiteral("Quick Save") : QStringLiteral("подтверждён")));

                emit fileTransferStarted(currentFileName, expectedFileSize, sender);

                QDir().mkpath(m_downloadFolder);
                currentTargetPath = QDir(m_downloadFolder).filePath(currentFileName);
                if (targetFile.isOpen()) targetFile.close();
                targetFile.setFileName(currentTargetPath);
                if (!targetFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    // Фоллбэк в локальную папку приложения (актуально на Android без SAF-доступа)
                    const QString fallbackDir =
                        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/Downloads");
                    QDir().mkpath(fallbackDir);
                    currentTargetPath = QDir(fallbackDir).filePath(currentFileName);
                    targetFile.setFileName(currentTargetPath);
                    (void)targetFile.open(QIODevice::WriteOnly | QIODevice::Truncate);
                }
            }
        } else if (header.type == PacketType::FileDataChunk) {
            if (targetFile.isOpen() && payload.size() >= sizeof(ChunkHeader)) {
                ChunkHeader ch{};
                std::memcpy(&ch, payload.data(), sizeof(ChunkHeader));

                const char *fileBytes = reinterpret_cast<const char *>(payload.data() + sizeof(ChunkHeader));
                const qint64 written = targetFile.write(fileBytes, static_cast<qint64>(ch.chunkSize));
                if (written > 0) {
                    currentReceivedBytes += static_cast<uint64_t>(written);
                    emit fileTransferProgress(currentFileName, currentReceivedBytes, expectedFileSize);
                }
            }
        } else if (header.type == PacketType::FileTransferEnd) {
            if (targetFile.isOpen()) {
                targetFile.flush();
                targetFile.close();

                QString finalSavedPath = currentTargetPath;
                QString auditLocation = currentTargetPath;

#ifdef Q_OS_ANDROID
                QJniObject jSrc = QJniObject::fromString(currentTargetPath);
                QJniObject jName = QJniObject::fromString(currentFileName);
                QJniObject jUri = QJniObject::callStaticObjectMethod(
                    "org/windrop/app/WinDropActivity",
                    "saveToPublicDownloads",
                    "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                    jSrc.object<jstring>(),
                    jName.object<jstring>());
                if (jUri.isValid()) {
                    const QString contentUri = jUri.toString();
                    if (!contentUri.isEmpty()) {
                        QFile::remove(currentTargetPath);
                        finalSavedPath = contentUri;
                        auditLocation = QStringLiteral("Загрузки/WinDrop/%1").arg(currentFileName);
                    }
                }
#endif

                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("TRANSFER"), QStringLiteral("SUCCESS"),
                    clientIp,
                    QStringLiteral("Файл «%1» успешно принят (%2 байт) → %3")
                        .arg(currentFileName).arg(expectedFileSize).arg(auditLocation));
                emit fileTransferCompleted(currentFileName, finalSavedPath, expectedFileSize);
                emit fileTransferCompletedFrom(currentFileName, finalSavedPath, expectedFileSize, currentSenderName, clientIp, currentSenderDeviceId);
            }
        } else if (header.type == PacketType::TextMessage) {
            if (payload.size() >= sizeof(TextMessagePayload) - 24) {
                TextMessagePayload msg{};
                std::memcpy(&msg, payload.data(), std::min(payload.size(), sizeof(msg)));
                const QString senderStr = QString::fromUtf8(msg.sender);
                const QString textStr = QString::fromUtf8(msg.text);
                const QString senderDevId = QString::fromUtf8(msg.senderDeviceId);
                const bool isBroadcast = (header.targetMode == TargetMode::Broadcast);
                const QString modeStr = isBroadcast
                    ? QStringLiteral("Broadcast")
                    : (header.targetMode == TargetMode::Group ? QStringLiteral("Group") : QStringLiteral("Direct"));

                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("MESSAGE"), QStringLiteral("SUCCESS"),
                    senderDevId.isEmpty() ? clientIp : senderDevId,
                    QStringLiteral("Входящее сообщение от %1 [%2, %3 байт]")
                        .arg(senderStr, modeStr).arg(textStr.toUtf8().size()));
                emit textMessageReceived(senderStr, textStr, isBroadcast);
                emit textMessageReceivedFrom(senderStr, clientIp, senderDevId, textStr, isBroadcast);
            }
        } else if (header.type == PacketType::Diskonect) {
            break;
        }
    }

    if (targetFile.isOpen()) {
        targetFile.close();
    }

    socket.disconnectFromHost();
    emit clientDisconnected(clientIp);
}

} // namespace WinDrop::Net
