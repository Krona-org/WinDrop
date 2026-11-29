#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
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

    void sendFilesBundleAsync(const QString &targetIp,
                              int port,
                              const QString &bundleName,
                              const QStringList &paths,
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
    struct FolderFileEntry {
        QString absPath;
        QString relPath;
        uint64_t size = 0;
    };

    void runFolderStream(const QString &targetIp,
                         int port,
                         const QString &folderName,
                         const std::vector<QString> &relDirs,
                         const std::vector<FolderFileEntry> &files,
                         uint64_t totalBytes,
                         uint32_t skippedSymlinks,
                         const QString &senderName,
                         const QString &recipientName,
                         TargetMode mode,
                         const QString &senderDeviceId);

    std::atomic<bool> m_isSending{false};
    std::thread m_workerThread;
};

} // namespace WinDrop::Net
