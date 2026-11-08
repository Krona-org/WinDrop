#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <QObject>
#include <QString>
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include <functional>

#include "protocol.h"

namespace WinDrop::Net {

class Server : public QObject {
    Q_OBJECT

public:
    using ConfirmCallback = std::function<bool(const QString &fileName, uint64_t size, const QString &sender)>;

    explicit Server(QObject *parent = nullptr);
    ~Server() override;

    // Запуск сервера с автоматическим подбором свободного порта (8000..8010)
    bool start(int port = DEFAULT_PORT);
    void stop();

    [[nodiscard]] bool isRunning() const { return m_isRunning.load(); }
    [[nodiscard]] int getPort() const { return m_port; }

    void setDownloadFolder(const QString &path) { m_downloadFolder = path; }
    [[nodiscard]] QString getDownloadFolder() const { return m_downloadFolder; }

    void setConfirmCallback(ConfirmCallback cb) { m_confirmCallback = cb; }
    void setQuickSave(bool enabled) { m_quickSave = enabled; }
    [[nodiscard]] bool isQuickSave() const { return m_quickSave; }

    // Получить реальный физический IP-адрес Wi-Fi/Ethernet адаптера (без WSL/Hyper-V)
    [[nodiscard]] static QString getLocalIpAddress();

signals:
    void clientConnected(const QString &ip);
    void clientDisconnected(const QString &ip);
    void fileTransferStarted(const QString &fileName, uint64_t totalBytes, const QString &sender);
    void fileTransferProgress(const QString &fileName, uint64_t receivedBytes, uint64_t totalBytes);
    void fileTransferCompleted(const QString &fileName, const QString &savedPath, uint64_t totalBytes);
    void textMessageReceived(const QString &sender, const QString &text, bool isBroadcast);
    void logMessage(const QString &logText);

private:
    std::atomic<bool> m_isRunning{false};
    SOCKET m_listenSocket = INVALID_SOCKET;
    int m_port = DEFAULT_PORT;
    QString m_downloadFolder = "Загрузки";
    bool m_quickSave = false;
    ConfirmCallback m_confirmCallback = nullptr;

    std::thread m_listenerThread;
    CRITICAL_SECTION m_clientsLock;

    void listenerLoop();
    void handleClient(SOCKET clientSocket, sockaddr_in clientAddr);
    static bool receiveExact(SOCKET s, void *buffer, size_t length);
};

} // namespace WinDrop::Net
