#include "client.h"
#include <QFileInfo>
#include <vector>

namespace WinDrop::Net {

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

bool Client::sendAll(SOCKET s, const void *data, size_t length)
{
    size_t total = 0;
    const char *ptr = static_cast<const char*>(data);
    while (total < length) {
        int sent = send(s, ptr + total, static_cast<int>(length - total), 0);
        if (sent <= 0) {
            return false;
        }
        total += sent;
    }
    return true;
}

bool Client::receiveExact(SOCKET s, void *buffer, size_t length)
{
    size_t total = 0;
    char *ptr = static_cast<char*>(buffer);
    while (total < length) {
        int bytes = recv(s, ptr + total, static_cast<int>(length - total), 0);
        if (bytes <= 0) {
            return false;
        }
        total += bytes;
    }
    return true;
}

void Client::sendFileAsync(const QString &targetIp, int port,
                           const QString &filePath,
                           const QString &senderName,
                           const QString &recipientName)
{
    if (m_isSending.load()) {
        emit transferFailed("Уже выполняется отправка другого файла");
        return;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_isSending.store(true);

    m_workerThread = std::thread([this, targetIp, port, filePath, senderName, recipientName]() {
        std::wstring wFilePath = filePath.toStdWString();
        QString fileName = QFileInfo(filePath).fileName();

        HANDLE hFile = CreateFileW(
            wFilePath.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );

        if (hFile == INVALID_HANDLE_VALUE) {
            emit transferFailed(QString("Не удалось открыть файл: %1").arg(fileName));
            m_isSending.store(false);
            return;
        }

        LARGE_INTEGER liSize{};
        if (!GetFileSizeEx(hFile, &liSize)) {
            CloseHandle(hFile);
            emit transferFailed("Не удалось определить размер файла");
            m_isSending.store(false);
            return;
        }

        uint64_t fileSize = static_cast<uint64_t>(liSize.QuadPart);
        emit transferStarted(fileName, fileSize);

        WSADATA wsaData{};
        if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
            CloseHandle(hFile);
            emit transferFailed("Ошибка инициализации Winsock на клиенте");
            m_isSending.store(false);
            return;
        }

        SOCKET clientSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (clientSocket == INVALID_SOCKET) {
            CloseHandle(hFile);
            WSACleanup();
            emit transferFailed("Не удалось создать клиентский сокет");
            m_isSending.store(false);
            return;
        }

        sockaddr_in serverAddr{};
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_port = htons(static_cast<u_short>(port));
        inet_pton(AF_INET, targetIp.toUtf8().constData(), &serverAddr.sin_addr);

        if (::connect(clientSocket, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR) {
            CloseHandle(hFile);
            closesocket(clientSocket);
            WSACleanup();
            emit transferFailed(QString("Не удалось подключиться к %1:%2").arg(targetIp).arg(port));
            m_isSending.store(false);
            return;
        }

        Packet req = Packet::makeFileRequest(
            fileName.toStdWString(),
            fileSize,
            senderName.toStdWString(),
            recipientName.toStdWString()
        );

        auto reqBytes = req.serialize();
        if (!sendAll(clientSocket, reqBytes.data(), reqBytes.size())) {
            CloseHandle(hFile);
            closesocket(clientSocket);
            WSACleanup();
            emit transferFailed("Не удалось отправить запрос передачи");
            m_isSending.store(false);
            return;
        }

        PacketHeader respHdr{};
        if (!receiveExact(clientSocket, &respHdr, sizeof(respHdr)) ||
            respHdr.type != PacketType::FileSendResponse) 
        {
            CloseHandle(hFile);
            closesocket(clientSocket);
            WSACleanup();
            emit transferFailed("Сервер не ответил на запрос передачи");
            m_isSending.store(false);
            return;
        }

        if (respHdr.reserved == 0) {
            CloseHandle(hFile);
            closesocket(clientSocket);
            WSACleanup();
            emit transferFailed("Получатель отклонил прием файла");
            m_isSending.store(false);
            return;
        }

        std::vector<uint8_t> chunkBuffer(CHUNK_SIZE);
        uint64_t totalSent = 0;
        uint64_t chunkIndex = 0;

        while (totalSent < fileSize) {
            DWORD bytesToRead = static_cast<DWORD>(std::min<uint64_t>(CHUNK_SIZE, fileSize - totalSent));
            DWORD bytesRead = 0;

            if (!ReadFile(hFile, chunkBuffer.data(), bytesToRead, &bytesRead, NULL) || bytesRead == 0) {
                break;
            }

            Packet chunk = Packet::makeChunk(chunkIndex++, std::span<const uint8_t>(chunkBuffer.data(), bytesRead));
            auto chunkBytes = chunk.serialize();

            if (!sendAll(clientSocket, chunkBytes.data(), chunkBytes.size())) {
                break;
            }

            totalSent += bytesRead;
            emit transferProgress(totalSent, fileSize);
        }

        if (totalSent == fileSize) {
            Packet endPkt(PacketType::FileTransferEnd);
            auto endBytes = endPkt.serialize();
            sendAll(clientSocket, endBytes.data(), endBytes.size());
            emit transferCompleted(fileName, fileSize);
        } else {
            emit transferFailed("Передача была прервана из-за ошибки сети");
        }

        CloseHandle(hFile);
        closesocket(clientSocket);
        WSACleanup();

        m_isSending.store(false);
    });
}

void Client::sendMessageAsync(const QString &targetIp, int port,
                              const QString &sender, const QString &recipient,
                              const QString &text, bool isBroadcast)
{
    std::thread([targetIp, port, sender, recipient, text, isBroadcast]() {
        WSADATA wsaData{};
        if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) return;

        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) {
            WSACleanup();
            return;
        }

        sockaddr_in serverAddr{};
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_port = htons(static_cast<u_short>(port));
        inet_pton(AF_INET, targetIp.toUtf8().constData(), &serverAddr.sin_addr);

        if (::connect(s, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) != SOCKET_ERROR) {
            Packet p(PacketType::TextMessage, isBroadcast ? TargetMode::Broadcast : TargetMode::Direct);
            TextMessagePayload payload{};
            wcsncpy_s(payload.sender, sender.toStdWString().c_str(), 63);
            wcsncpy_s(payload.recipient, recipient.toStdWString().c_str(), 63);
            wcsncpy_s(payload.text, text.toStdWString().c_str(), 1023);

            p.setPayload({ reinterpret_cast<const uint8_t*>(&payload), sizeof(payload) });
            auto bytes = p.serialize();
            sendAll(s, bytes.data(), bytes.size());
        }

        closesocket(s);
        WSACleanup();
    }).detach();
}

} // namespace WinDrop::Net
