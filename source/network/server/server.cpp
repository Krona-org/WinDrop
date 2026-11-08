#include "server.h"
#include <iostream>
#include <QNetworkInterface>
#include <QDir>
#include <QStandardPaths>

namespace WinDrop::Net {

Server::Server(QObject *parent)
    : QObject(parent)
{
    InitializeCriticalSection(&m_clientsLock);
    // По умолчанию папка "Загрузки" пользователя или локальная "Загрузки"
    QString defaultDownloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (defaultDownloads.isEmpty()) {
        defaultDownloads = "Загрузки";
    }
    m_downloadFolder = defaultDownloads;
}

Server::~Server()
{
    stop();
    DeleteCriticalSection(&m_clientsLock);
}

bool Server::start(int port)
{
    if (m_isRunning.load()) {
        return true;
    }

    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        emit logMessage("Ошибка инициализации Winsock");
        return false;
    }

    m_listenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_listenSocket == INVALID_SOCKET) {
        emit logMessage("Не удалось создать сокет сервера");
        WSACleanup();
        return false;
    }

    int opt = 1;
    setsockopt(m_listenSocket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    // Пробуем занять порт. Если занят (например, запущена 2-я копия WinDrop) — перебираем port..port+15
    bool bound = false;
    for (int p = port; p <= port + 15; ++p) {
        sockaddr_in serverAddr{};
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_addr.s_addr = INADDR_ANY;
        serverAddr.sin_port = htons(static_cast<u_short>(p));

        if (bind(m_listenSocket, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) != SOCKET_ERROR) {
            m_port = p;
            bound = true;
            break;
        }
    }

    if (!bound) {
        emit logMessage("Не удалось привязать сокет ни к одному порту диапазона");
        closesocket(m_listenSocket);
        m_listenSocket = INVALID_SOCKET;
        WSACleanup();
        return false;
    }

    if (listen(m_listenSocket, SOMAXCONN) == SOCKET_ERROR) {
        emit logMessage("Ошибка listen()");
        closesocket(m_listenSocket);
        m_listenSocket = INVALID_SOCKET;
        WSACleanup();
        return false;
    }

    m_isRunning.store(true);
    m_listenerThread = std::thread(&Server::listenerLoop, this);

    emit logMessage(QString("Сервер запущен на порту %1").arg(m_port));
    return true;
}

void Server::stop()
{
    if (!m_isRunning.load()) {
        return;
    }

    m_isRunning.store(false);

    if (m_listenSocket != INVALID_SOCKET) {
        closesocket(m_listenSocket);
        m_listenSocket = INVALID_SOCKET;
    }

    if (m_listenerThread.joinable()) {
        m_listenerThread.join();
    }

    WSACleanup();
    emit logMessage("Сервер остановлен");
}

QString Server::getLocalIpAddress()
{
    const QList<QHostAddress> addresses = QNetworkInterface::allAddresses();
    QString fallback = "127.0.0.1";

    for (const auto &addr : addresses) {
        if (addr.protocol() == QAbstractSocket::IPv4Protocol && !addr.isLoopback()) {
            QString str = addr.toString();
            // Приоритет реальным физическим адаптерам локальной сети
            if (str.startsWith("192.168.") || str.startsWith("10.")) {
                return str;
            }
            // Отсеиваем виртуальные адаптеры Hyper-V, WSL, Docker (172.16..172.31)
            if (!str.startsWith("172.")) {
                fallback = str;
            }
        }
    }
    return fallback;
}

bool Server::receiveExact(SOCKET s, void *buffer, size_t length)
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

void Server::listenerLoop()
{
    while (m_isRunning.load()) {
        sockaddr_in clientAddr{};
        int addrLen = sizeof(clientAddr);

        SOCKET clientSocket = accept(m_listenSocket, reinterpret_cast<sockaddr*>(&clientAddr), &addrLen);
        if (clientSocket == INVALID_SOCKET) {
            if (!m_isRunning.load()) break;
            continue;
        }

        std::thread(&Server::handleClient, this, clientSocket, clientAddr).detach();
    }
}

void Server::handleClient(SOCKET clientSocket, sockaddr_in clientAddr)
{
    char ipBuffer[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, &clientAddr.sin_addr, ipBuffer, INET_ADDRSTRLEN);
    QString clientIp = QString::fromLatin1(ipBuffer);

    emit clientConnected(clientIp);

    HANDLE hTargetFile = INVALID_HANDLE_VALUE;
    uint64_t expectedFileSize = 0;
    uint64_t currentReceivedBytes = 0;
    QString currentFileName;

    while (m_isRunning.load()) {
        PacketHeader header{};
        if (!receiveExact(clientSocket, &header, sizeof(header))) {
            break;
        }

        if (header.magic != PROTOCOL_MAGIC) {
            break;
        }

        std::vector<uint8_t> payload(header.payloadSize);
        if (header.payloadSize > 0) {
            if (!receiveExact(clientSocket, payload.data(), payload.size())) {
                break;
            }
        }

        if (header.type == PacketType::FileSendRequest) {
            if (payload.size() >= sizeof(FileInfoPayload)) {
                FileInfoPayload info{};
                memcpy(&info, payload.data(), sizeof(info));

                currentFileName = QString::fromWCharArray(info.fileName);
                expectedFileSize = info.fileSize;
                currentReceivedBytes = 0;
                QString sender = QString::fromWCharArray(info.senderName);

                // Запрос подтверждения у пользователя (если не включено "быстрое сохранение")
                bool accepted = true;
                if (!m_quickSave && m_confirmCallback) {
                    accepted = m_confirmCallback(currentFileName, expectedFileSize, sender);
                }

                // Отправляем ответ: 1 = принято, 0 = отклонено
                Packet resp(PacketType::FileSendResponse);
                resp.header.reserved = accepted ? 1 : 0;
                auto respBytes = resp.serialize();
                send(clientSocket, reinterpret_cast<const char*>(respBytes.data()), static_cast<int>(respBytes.size()), 0);

                if (!accepted) {
                    break; // Пользователь отказался принимать файл
                }

                emit fileTransferStarted(currentFileName, expectedFileSize, sender);

                // Создаем выбранную папку загрузки через WinAPI
                std::wstring dirPath = m_downloadFolder.toStdWString();
                CreateDirectoryW(dirPath.c_str(), NULL);
                std::wstring targetPath = dirPath + L"\\" + std::wstring(info.fileName);

                hTargetFile = CreateFileW(
                    targetPath.c_str(),
                    GENERIC_WRITE,
                    0,
                    NULL,
                    CREATE_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL,
                    NULL
                );
            }
        }
        else if (header.type == PacketType::FileDataChunk) {
            if (hTargetFile != INVALID_HANDLE_VALUE && payload.size() >= sizeof(ChunkHeader)) {
                ChunkHeader ch{};
                memcpy(&ch, payload.data(), sizeof(ch));

                const uint8_t *fileBytes = payload.data() + sizeof(ChunkHeader);
                DWORD bytesToWrite = ch.chunkSize;
                DWORD written = 0;

                WriteFile(hTargetFile, fileBytes, bytesToWrite, &written, NULL);
                currentReceivedBytes += written;

                emit fileTransferProgress(currentFileName, currentReceivedBytes, expectedFileSize);
            }
        }
        else if (header.type == PacketType::FileTransferEnd) {
            if (hTargetFile != INVALID_HANDLE_VALUE) {
                CloseHandle(hTargetFile);
                hTargetFile = INVALID_HANDLE_VALUE;

                std::wstring targetPath = m_downloadFolder.toStdWString() + L"\\" + currentFileName.toStdWString();
                emit fileTransferCompleted(currentFileName, QString::fromStdWString(targetPath), expectedFileSize);
            }
        }
        else if (header.type == PacketType::TextMessage) {
            if (payload.size() >= sizeof(TextMessagePayload)) {
                TextMessagePayload msg{};
                memcpy(&msg, payload.data(), sizeof(msg));
                emit textMessageReceived(
                    QString::fromWCharArray(msg.sender),
                    QString::fromWCharArray(msg.text),
                    header.targetMode == TargetMode::Broadcast
                );
            }
        }
        else if (header.type == PacketType::Diskonect) {
            break;
        }
    }

    if (hTargetFile != INVALID_HANDLE_VALUE) {
        CloseHandle(hTargetFile);
    }

    closesocket(clientSocket);
    emit clientDisconnected(clientIp);
}

} // namespace WinDrop::Net
