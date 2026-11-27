#pragma once

#include <QObject>
#include <QString>
#include <QTcpServer>
#include <atomic>
#include <functional>

#include "protocol.h"

namespace WinDrop::Net {

class Server : public QObject {
    Q_OBJECT

public:
    using ConfirmCallback = std::function<bool(const QString &fileName, uint64_t size, const QString &sender, const QString &senderIp, const QString &senderDeviceId)>;

    explicit Server(QObject *parent = nullptr);
    ~Server() override;

    // Запуск TCP-сервера с автоматическим подбором свободного порта (8000..8015)
    bool start(int port = DEFAULT_PORT);
    void stop();

    [[nodiscard]] bool isRunning() const { return m_isRunning.load(); }
    [[nodiscard]] int getPort() const { return m_port; }

    void setDownloadFolder(const QString &path) { m_downloadFolder = path; }
    [[nodiscard]] QString getDownloadFolder() const { return m_downloadFolder; }

    void setConfirmCallback(ConfirmCallback cb) { m_confirmCallback = std::move(cb); }
    void setQuickSave(bool enabled) { m_quickSave = enabled; }
    [[nodiscard]] bool isQuickSave() const { return m_quickSave; }

    // Получить реальный физический IPv4-адрес Wi-Fi/Ethernet адаптера
    [[nodiscard]] static QString getLocalIpAddress();

signals:
    void clientConnected(const QString &ip);
    void clientDisconnected(const QString &ip);
    void fileTransferStarted(const QString &fileName, uint64_t totalBytes, const QString &sender);
    void fileTransferProgress(const QString &fileName, uint64_t receivedBytes, uint64_t totalBytes);
    void fileTransferCompleted(const QString &fileName, const QString &savedPath, uint64_t totalBytes);
    void fileTransferCompletedFrom(const QString &fileName, const QString &savedPath, uint64_t totalBytes, const QString &sender, const QString &senderIp, const QString &senderDeviceId);
    void folderTransferCompletedFrom(const QString &folderName, const QString &savedPath, uint64_t totalBytes, uint32_t verifiedFiles, uint32_t corruptedFiles, bool rootHashMatch, const QString &sender, const QString &senderIp, const QString &senderDeviceId);
    void textMessageReceived(const QString &sender, const QString &text, bool isBroadcast);
    void textMessageReceivedFrom(const QString &sender, const QString &senderIp, const QString &senderDeviceId, const QString &text, bool isBroadcast);
    void logMessage(const QString &logText);

private:
    class InternalTcpServer;

    std::atomic<bool> m_isRunning{false};
    InternalTcpServer *m_tcpServer = nullptr;
    int m_port = DEFAULT_PORT;
    QString m_downloadFolder;
    bool m_quickSave = false;
    ConfirmCallback m_confirmCallback = nullptr;

    void handleClientDescriptor(qintptr socketDescriptor);
};

} // namespace WinDrop::Net
