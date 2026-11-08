#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <QObject>
#include <QString>
#include <atomic>
#include <functional>
#include <thread>

#include "protocol.h"

namespace WinDrop::Net {

class Client : public QObject {
  Q_OBJECT

public:
  explicit Client(QObject *parent = nullptr);
  ~Client() override;

  // Асинхронная отправка файла в отдельном потоке ОС (не блокирует UI)
  void sendFileAsync(const QString &targetIp, int port, const QString &filePath,
                     const QString &senderName,
                     const QString &recipientName = "");

  // Отправка простого текстового сообщения
  void sendMessageAsync(const QString &targetIp, int port,
                        const QString &sender, const QString &recipient,
                        const QString &text, bool isBroadcast = false);

signals:
  void transferStarted(const QString &fileName, uint64_t totalBytes);
  void transferProgress(uint64_t sentBytes, uint64_t totalBytes);
  void transferCompleted(const QString &fileName, uint64_t totalBytes);
  void transferFailed(const QString &errorMessage);

private:
  std::atomic<bool> m_isSending{false};
  std::thread m_workerThread;

  // Системный хелпер: гарантированная отправка всех байтов в сокет
  static bool sendAll(SOCKET s, const void *data, size_t length);
  static bool receiveExact(SOCKET s, void *buffer, size_t length);
};

} // namespace WinDrop::Net