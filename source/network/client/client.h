#pragma once

#include <QObject>
#include <QString>
#include <atomic>
#include <thread>

#include "protocol.h"

namespace WinDrop::Net {

class Client : public QObject {
    Q_OBJECT

public:
    explicit Client(QObject *parent = nullptr);
    ~Client() override;

    void sendFileAsync(const QString &targetIp,
                       int port,
                       const QString &filePath,
                       const QString &senderName,
                       const QString &recipientName = {},
                       TargetMode mode = TargetMode::Direct,
                       const QString &senderDeviceId = {});

    void sendFolderAsync(const QString &targetIp,
                         int port,
                         const QString &folderPath,
                         const QString &senderName,
                         const QString &recipientName = {},
                         TargetMode mode = TargetMode::Direct,
                         const QString &senderDeviceId = {});

    void sendMessageAsync(const QString &targetIp,
                          int port,
                          const QString &sender,
                          const QString &recipient,
                          const QString &text,
                          TargetMode mode = TargetMode::Direct,
                          const QString &senderDeviceId = {});

signals:
    void transferStarted(const QString &fileName, uint64_t totalBytes);
    void transferProgress(uint64_t sentBytes, uint64_t totalBytes);
    void transferCompleted(const QString &fileName, uint64_t totalBytes);
    void transferFailed(const QString &errorMessage);

private:
    std::atomic<bool> m_isSending{false};
    std::thread m_workerThread;
};

} // namespace WinDrop::Net
