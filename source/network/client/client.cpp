#include "client.h"
#include "audit.h"

#include <QFile>
#include <QFileInfo>
#include <QTcpSocket>
#include <vector>

namespace WinDrop::Net {

namespace {

bool sendAllSocket(QTcpSocket &sock, const void *data, size_t length) {
    const char *ptr = static_cast<const char *>(data);
    size_t total = 0;
    while (total < length) {
        const qint64 n = sock.write(ptr + total, static_cast<qint64>(length - total));
        if (n <= 0) return false;
        total += static_cast<size_t>(n);
        if (!sock.waitForBytesWritten(8000)) return false;
    }
    return true;
}

bool receiveExactSocket(QTcpSocket &sock, void *buffer, size_t length) {
    char *ptr = static_cast<char *>(buffer);
    size_t total = 0;
    while (total < length) {
        if (sock.bytesAvailable() == 0) {
            if (!sock.waitForReadyRead(30000)) return false;
        }
        const qint64 n = sock.read(ptr + total, static_cast<qint64>(length - total));
        if (n <= 0) return false;
        total += static_cast<size_t>(n);
    }
    return true;
}

} // namespace

Client::Client(QObject *parent)
    : QObject(parent)
{
}

Client::~Client()
{
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
}

void Client::sendFileAsync(const QString &targetIp, int port,
                           const QString &filePath,
                           const QString &senderName,
                           const QString &recipientName,
                           TargetMode mode,
                           const QString &senderDeviceId)
{
    if (m_isSending.load()) {
        emit transferFailed(QStringLiteral("Уже выполняется отправка другого файла"));
        return;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_isSending.store(true);

    m_workerThread = std::thread([this, targetIp, port, filePath, senderName, recipientName, mode, senderDeviceId]() {
        QFile file(filePath);
        const QString fileName = QFileInfo(filePath).fileName();
        if (!file.open(QIODevice::ReadOnly)) {
            emit transferFailed(QStringLiteral("Не удалось открыть файл: %1").arg(fileName));
            m_isSending.store(false);
            return;
        }

        const uint64_t fileSize = static_cast<uint64_t>(file.size());
        emit transferStarted(fileName, fileSize);

        QTcpSocket socket;
        socket.connectToHost(targetIp, static_cast<quint16>(port));
        if (!socket.waitForConnected(5000)) {
            emit transferFailed(QStringLiteral("Не удалось подключиться к %1:%2").arg(targetIp).arg(port));
            m_isSending.store(false);
            return;
        }

        Packet req = Packet::makeFileRequest(
            fileName.toUtf8().toStdString(),
            fileSize,
            senderName.toUtf8().toStdString(),
            recipientName.toUtf8().toStdString(),
            mode,
            senderDeviceId.toUtf8().toStdString()
        );

        const auto reqBytes = req.serialize();
        if (!sendAllSocket(socket, reqBytes.data(), reqBytes.size())) {
            emit transferFailed(QStringLiteral("Не удалось отправить запрос передачи"));
            m_isSending.store(false);
            return;
        }

        PacketHeader respHdr{};
        if (!receiveExactSocket(socket, &respHdr, sizeof(respHdr)) ||
            respHdr.type != PacketType::FileSendResponse) {
            emit transferFailed(QStringLiteral("Получатель не ответил на запрос передачи"));
            m_isSending.store(false);
            return;
        }

        if (respHdr.reserved == 0) {
            emit transferFailed(QStringLiteral("Получатель отклонил приём файла"));
            m_isSending.store(false);
            return;
        }

        std::vector<uint8_t> chunkBuffer(CHUNK_SIZE);
        uint64_t totalSent = 0;
        uint64_t chunkIndex = 0;

        while (totalSent < fileSize) {
            const qint64 bytesRead = file.read(
                reinterpret_cast<char *>(chunkBuffer.data()),
                static_cast<qint64>(std::min<uint64_t>(CHUNK_SIZE, fileSize - totalSent)));
            if (bytesRead <= 0) break;

            Packet chunk = Packet::makeChunk(
                chunkIndex++,
                std::span<const uint8_t>(chunkBuffer.data(), static_cast<size_t>(bytesRead)));
            const auto chunkBytes = chunk.serialize();
            if (!sendAllSocket(socket, chunkBytes.data(), chunkBytes.size())) {
                break;
            }

            totalSent += static_cast<uint64_t>(bytesRead);
            emit transferProgress(totalSent, fileSize);
        }

        if (totalSent == fileSize) {
            Packet endPkt(PacketType::FileTransferEnd);
            const auto endBytes = endPkt.serialize();
            sendAllSocket(socket, endBytes.data(), endBytes.size());

            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("SUCCESS"),
                targetIp,
                QStringLiteral("Отправлен файл «%1» (%2 байт) → %3:%4")
                    .arg(fileName).arg(fileSize).arg(targetIp).arg(port));
            emit transferCompleted(fileName, fileSize);
        } else {
            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("ERROR"),
                targetIp,
                QStringLiteral("Обрыв отправки файла «%1» на %2:%3").arg(fileName, targetIp).arg(port));
            emit transferFailed(QStringLiteral("Передача была прервана из-за ошибки сети"));
        }

        socket.disconnectFromHost();
        m_isSending.store(false);
    });
}

void Client::sendMessageAsync(const QString &targetIp, int port,
                              const QString &sender, const QString &recipient,
                              const QString &text, TargetMode mode,
                              const QString &senderDeviceId)
{
    std::thread([targetIp, port, sender, recipient, text, mode, senderDeviceId]() {
        QTcpSocket socket;
        socket.connectToHost(targetIp, static_cast<quint16>(port));
        if (socket.waitForConnected(4000)) {
            Packet p(PacketType::TextMessage, mode);
            TextMessagePayload payload{};
            copyUtf8(payload.sender, sizeof(payload.sender), sender.toUtf8().toStdString());
            copyUtf8(payload.recipient, sizeof(payload.recipient), recipient.toUtf8().toStdString());
            copyUtf8(payload.text, sizeof(payload.text), text.toUtf8().toStdString());
            copyUtf8(payload.senderDeviceId, sizeof(payload.senderDeviceId), senderDeviceId.toUtf8().toStdString());

            p.setPayload({reinterpret_cast<const uint8_t *>(&payload), sizeof(payload)});
            const auto bytes = p.serialize();
            sendAllSocket(socket, bytes.data(), bytes.size());
            socket.disconnectFromHost();
        }
    }).detach();
}

} // namespace WinDrop::Net
