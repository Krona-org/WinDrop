#pragma once

#include <QObject>
#include <QString>
#include <QTcpServer>
#include <atomic>
#include <functional>
#include <mutex>
#include <set>

#include "protocol.h"

namespace WinDrop::Net {

/// @brief TCP-сервер для приема файлов, каталогов и текстовых сообщений WinDrop
/// @details Слущает входящие TCP-подключения, обрабатывает клиентов в отдельных
/// потоках, поддерживает докачку файлов (.wdpart), потоковую передачу каталогов
/// с проверкой SHA-256 и режим автосохранения
class Server : public QObject {
    Q_OBJECT

  public:
    /// @brief Функция обратного вызова для подстверждения приема входящего файла каталога
    /// @details Вызывается при отключенном Quick Save, возвращает true для принятия передачи
    using ConfirmCallback = std::function<bool(const QString &fileName,      // Имя файла
                                               uint64_t size,                // Размер файла
                                               const QString &sender,        // Имя отправителя
                                               const QString &senderIp,      // Адрес отправителя
                                               const QString &senderDeviceId // Устройство отправителя
                                               )>;

    /// @brief Конструктор TCP-сервера
    /// @param parent Родительский объект Qt (по умолчанию nullptr)
    explicit Server(QObject *parent = nullptr);
    /// @brief Останавливает сервер и освобождает сетевые ресурсы
    ~Server() override;

    /// @brief Запускает TCP-сервер с автоматическим подбором свободного порта (8000..8015)
    /// @param port Начальный порт для привязки (по умолчанию DEFAULT_PORT)
    /// @return true, если сервер успешно запущен, иначе false
    bool start(int port = DEFAULT_PORT);

    /// @brief Останавливает прослушивание входящих подключений
    void stop();

    /// @brief Возвращает состояние работы сервера
    /// @return true, если сервер запущен
    [[nodiscard]] bool isRunning() const { return m_isRunning.load(); }

    /// @brief Возвращает фактический порт, на котором запущен сервер
    [[nodiscard]] int getPort() const { return m_port; }

    /// @brief Задаёт каталог для сохранения входящих файлов и папок
    /// @param path Путь к каталогу загрузок
    void setDownloadFolder(const QString &path) { m_downloadFolder = path; }

    /// @brief Возвращает текущий каталог для сохранения входящих файлов
    [[nodiscard]] QString getDownloadFolder() const { return m_downloadFolder; }

    /// @brief Устанавливает обработчик подтверждения входящих передач
    /// @param cb Функция подтверждения (вызывается, если Quick Save выключен)
    void setConfirmCallback(ConfirmCallback cb) { m_confirmCallback = std::move(cb); }

    /// @brief Включает или отключает режим автоприёма файлов без подтверждения (Quick Save)
    /// @param enabled true — принимать файлы автоматически, false — запрашивать подтверждение
    void setQuickSave(bool enabled) { m_quickSave = enabled; }

    /// @brief Возвращает состояние режима Quick Save
    [[nodiscard]] bool isQuickSave() const { return m_quickSave; }

    /// @brief Определяет реальный локальный IPv4-адрес устройства в сети
    /// @return Строка с IPv4-адресом (например, "192.168.1.10")
    [[nodiscard]] static QString getLocalIpAddress();

  signals:
    void clientConnected(const QString &ip);
    void clientDisconnected(const QString &ip);
    void fileTransferStarted(const QString &fileName, uint64_t totalBytes, const QString &sender);
    void fileTransferProgress(const QString &fileName, uint64_t receivedBytes, uint64_t totalBytes);
    void fileTransferCompleted(const QString &fileName, const QString &savedPath, uint64_t totalBytes);
    void fileTransferCompletedFrom(const QString &fileName, const QString &savedPath, uint64_t totalBytes,
                                   const QString &sender, const QString &senderIp, const QString &senderDeviceId);
    void folderTransferCompletedFrom(const QString &folderName, const QString &savedPath, uint64_t totalBytes,
                                     uint32_t verifiedFiles, uint32_t corruptedFiles, bool rootHashMatch,
                                     const QString &sender, const QString &senderIp, const QString &senderDeviceId);
    void transferSessionStarted(uint64_t transferId, const QString &fileName, uint64_t totalBytes,
                                const QString &sender);
    void transferSessionProgress(uint64_t transferId, const QString &fileName, uint64_t receivedBytes,
                                 uint64_t totalBytes);
    void transferSessionFinished(uint64_t transferId, const QString &statusText, bool success);
    void textMessageReceived(const QString &sender, const QString &text, bool isBroadcast);
    void textMessageReceivedFrom(const QString &sender, const QString &senderIp, const QString &senderDeviceId,
                                 const QString &text, bool isBroadcast);
    void logMessage(const QString &logText);

  private:
    class InternalTcpServer;

    std::atomic<bool> m_isRunning{false};
    InternalTcpServer *m_tcpServer = nullptr;
    int m_port = DEFAULT_PORT;
    QString m_downloadFolder;
    bool m_quickSave = false;
    ConfirmCallback m_confirmCallback = nullptr;
    std::mutex m_pathMutex;
    std::set<QString> m_activePartPaths;
    std::atomic<uint64_t> m_nextTransferId{1};

    void handleClientDescriptor(qintptr socketDescriptor);
};

} // namespace WinDrop::Net
