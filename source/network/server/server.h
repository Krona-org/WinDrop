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
/// @details Слушает входящие TCP-подключения, обрабатывает клиентов в отдельных
/// потоках, поддерживает докачку файлов (.wdpart), потоковую передачу каталогов
/// с проверкой SHA-256 и режим автосохранения
class Server : public QObject {
    Q_OBJECT

  public:
    /// @brief Функция обратного вызова для подтверждения приема входящего файла или каталога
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
    /// @brief Испускается при подключении нового TCP-клиента
    /// @param ip Адрес подключившегося клиента
    void clientConnected(const QString &ip);

    /// @brief Испускается при отключении TCP-клиента
    /// @param ip IP-адрес отключившегося клиента
    void clientDisconnected(const QString &ip);

    /// @brief Испускается при начале приёма входящего файла
    /// @param fileName Имя принимаемого файла
    /// @param totalBytes Общий размер файла в байтах
    /// @param sender Имя отправителя
    void fileTransferStarted(const QString &fileName, uint64_t totalBytes, const QString &sender);

    /// @brief Испускается по мере получения данных файла
    /// @param fileName Имя принимаемого файла
    /// @param receivedBytes Количество уже полученных байт
    /// @param totalBytes Общий размер файла в байтах
    void fileTransferProgress(const QString &fileName, uint64_t receivedBytes, uint64_t totalBytes);

    /// @brief Испускается после успешного сохранения принятого файла
    /// @param fileName Имя принятого файла
    /// @param savedPath Полный путь к сохранённому файлу на диске
    /// @param totalBytes Размер файла в байтах
    void fileTransferCompleted(const QString &fileName, const QString &savedPath, uint64_t totalBytes);

    /// @brief Испускается после приёма файла с расширенной информацией об отправителе
    /// @param fileName Имя принятого файла
    /// @param savedPath Полный путь к сохранённому файлу
    /// @param totalBytes Размер файла в байтах
    /// @param sender Имя отправителя
    /// @param senderIp IP-адрес отправителя
    /// @param senderDeviceId Уникальный идентификатор устройства отправителя
    void fileTransferCompletedFrom(const QString &fileName, const QString &savedPath, uint64_t totalBytes,
                                   const QString &sender, const QString &senderIp, const QString &senderDeviceId);

    /// @brief Испускается после завершения приёма каталога с результатами проверки SHA-256
    /// @param folderName Имя принятого каталога
    /// @param savedPath Полный путь к сохранённому каталогу
    /// @param totalBytes Общий размер всех файлов в байтах
    /// @param verifiedFiles Количество файлов, успешно прошедших проверку хэша
    /// @param corruptedFiles Количество повреждённых файлов
    /// @param rootHashMatch true, если корневой хэш каталога совпал
    /// @param sender Имя отправителя
    /// @param senderIp IP-адрес отправителя
    /// @param senderDeviceId Уникальный идентификатор устройства отправителя
    void folderTransferCompletedFrom(const QString &folderName, const QString &savedPath, uint64_t totalBytes,
                                     uint32_t verifiedFiles, uint32_t corruptedFiles, bool rootHashMatch,
                                     const QString &sender, const QString &senderIp, const QString &senderDeviceId);

    /// @brief Испускается при старте новой сессии приёма (файл или каталог)
    /// @param transferId Уникальный идентификатор сессии передачи
    /// @param fileName Имя принимаемого файла или каталога
    /// @param totalBytes Общий размер передачи в байтах
    /// @param sender Имя отправителя
    void transferSessionStarted(uint64_t transferId, const QString &fileName, uint64_t totalBytes,
                                const QString &sender);

    /// @brief Обновляет прогресс активной сессии приёма
    /// @param transferId Уникальный идентификатор сессии передачи
    /// @param fileName Имя файла или каталога
    /// @param receivedBytes Получено байт
    /// @param totalBytes Общий размер в байтах
    void transferSessionProgress(uint64_t transferId, const QString &fileName, uint64_t receivedBytes,
                                 uint64_t totalBytes);

    /// @brief Испускается при завершении сессии приёма (успешно или с ошибкой)
    /// @param transferId Уникальный идентификатор сессии передачи
    /// @param statusText Текстовый статус результата
    /// @param success true при успешном завершении, иначе false
    void transferSessionFinished(uint64_t transferId, const QString &statusText, bool success);

    /// @brief Испускается при получении текстового сообщения
    /// @param sender Имя отправителя
    /// @param text Текст сообщения
    /// @param isBroadcast true, если сообщение широковещательное
    void textMessageReceived(const QString &sender, const QString &text, bool isBroadcast);

    /// @brief Испускается при получении текстового сообщения с данными устройства отправителя
    /// @param sender Имя отправителя
    /// @param senderIp IP-адрес отправителя
    /// @param senderDeviceId Уникальный идентификатор устройства отправителя
    /// @param text Текст сообщения
    /// @param isBroadcast true, если сообщение широковещательное
    void textMessageReceivedFrom(const QString &sender, const QString &senderIp, const QString &senderDeviceId,
                                 const QString &text, bool isBroadcast);

    /// @brief Испускается для вывода диагностического сообщения в журнал сервера
    /// @param logText Текст записи лога
    void logMessage(const QString &logText);

  private:
    /// @brief Внутренний наследник QTcpServer для перехвата входящих дескрипторов сокетов
    class InternalTcpServer;
    /// @brief Внутренний обработчик сессии одного подключённого TCP-клиента
    class ClientSession;

    std::atomic<bool> m_isRunning{false};        ///< Флаг активного состояния сервера
    InternalTcpServer *m_tcpServer = nullptr;    ///< Внутренний TCP-сервер Qt
    int m_port = DEFAULT_PORT;                   ///< Фактический порт прослушивания
    QString m_downloadFolder;                    ///< Каталог сохранения принятых файлов
    bool m_quickSave = false;                    ///< Режим автоприёма файлов без подтверждения
    ConfirmCallback m_confirmCallback = nullptr; ///< Пользовательский обработчик подтверждения приёма
    std::mutex m_pathMutex;                      ///< Мьютекс для потокобезопасного доступа к m_activePartPaths
    std::set<QString> m_activePartPaths;         ///< Множество путей к активным временным файлам (.wdpart)
    std::atomic<uint64_t> m_nextTransferId{1};   ///< Счётчик для генерации уникальных ID сессий передачи

    /// @brief Обрабатывает входящее клиентское соединение в отдельном потоке
    /// @param socketDescriptor Системный дескриптор подключившегося TCP-сокета
    void handleClientDescriptor(qintptr socketDescriptor);
};

} // namespace WinDrop::Net
