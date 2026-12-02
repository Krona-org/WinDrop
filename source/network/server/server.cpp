#include "server.h"
#include "audit.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QStandardPaths>
#include <QTcpSocket>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace WinDrop::Net {

/// @brief Внутренний TCP-сервер для перехвата входящих подключений
/// @details Наследует QTcpServer и переопределяет incomingConnection(), чтобы
/// передавать обработку каждого клиента в отдельный поток std::thread
class Server::InternalTcpServer : public QTcpServer {
  public:
    /// @brief Конструктор внутреннего TCP-сервера
    /// @param owner Указатель на родительский объект server
    explicit InternalTcpServer(Server *owner) : QTcpServer(owner), m_owner(owner) {}

  protected:
    /// @brief Перехватывает новое входящее TCP-подключение
    /// @details Запускает handleClientDescriptor() в отдельном отсоединенном потоке
    /// @param socketDescriptor Системный дескриптор пдключившегося сокета
    void incomingConnection(qintptr socketDescriptor) override {
        if (!m_owner || !m_owner->isRunning())
            return;
        std::thread([owner = m_owner, socketDescriptor]() {
            owner->handleClientDescriptor(socketDescriptor);
        }).detach();
    }

  private:
    Server *m_owner = nullptr; ///< Указатель на родилельский сервер (влаелец)
};

namespace {

/// @brief Вспомогательная функция для чтения ровно length байт из TCP-сокета
/// @details Обычный sock.read(...) может вернуть только часть данных, а остальное придет чуть позже.
/// receiveExact дочитывает в цикле, пока не дойдет до конца
/// @param sock сокет текущего сервера
/// @param buffer буфер
/// @param length размер читаемого пакета байт
/// @param running флаг запущенного сервера
/// @return true on success, false otherwise
bool receiveExact(QTcpSocket &sock, void *buffer, size_t length, const std::atomic<bool> &running) {
    size_t total = 0;
    char *ptr = static_cast<char *>(buffer);
    while (total < length && running.load()) {
        if (sock.bytesAvailable() == 0) {
            if (!sock.waitForReadyRead(3000)) {
                if (sock.state() != QAbstractSocket::ConnectedState) {
                    return false;
                }
                continue;
            }
        }
        const qint64 n = sock.read(ptr + total, static_cast<qint64>(length - total));
        if (n <= 0) {
            return false;
        }
        total += static_cast<size_t>(n);
    }
    return total == length;
}

/// @brief Вспомогательная функция отправки всего буфера data длиной length в TCP-сокет
bool sendAll(QTcpSocket &sock, const void *data, size_t length) {
    const char *ptr = static_cast<const char *>(data);
    size_t total = 0;
    while (total < length) {
        const qint64 n = sock.write(ptr + total, static_cast<qint64>(length - total));
        if (n <= 0)
            return false;
        total += static_cast<size_t>(n);
        if (!sock.waitForBytesWritten(5000))
            return false;
    }
    return true;
}

/// @brief Вспомогательный метод настройки TCP-сокета
void tuneServerSocket(QTcpSocket &sock) {
    sock.setSocketOption(QAbstractSocket::LowDelayOption, 1);
#ifdef Q_OS_WIN
    sock.setSocketOption(QAbstractSocket::SendBufferSizeSocketOption, SOCKET_BUFFER_SIZE);
    sock.setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, SOCKET_BUFFER_SIZE);
#endif
    sock.setReadBufferSize(SOCKET_BUFFER_SIZE);
}

/// @brief Вспомогательный метод защиты от Zip-Slip
QString sanitizeRelativePath(const QString &rawPath) {
    QString p = rawPath;
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (p.contains(QChar('\0')))
        return {};
    while (p.startsWith(QLatin1Char('/')))
        p.remove(0, 1);
    if (p.isEmpty())
        return {};

    const QStringList parts = p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return {};

    QStringList clean;
    clean.reserve(parts.size());
    for (const QString &seg : parts) {
        if (seg == QStringLiteral(".") || seg == QStringLiteral(".."))
            return {};
        if (seg.contains(QLatin1Char(':')))
            return {}; // Блокируем Windows drive letters (C:)
        clean.push_back(seg);
    }
    return clean.join(QLatin1Char('/'));
}

// Поддержка длинных путей на Windows (> 260 символов, важно для node_modules / глубоких исходников)
QString toWinLongWritePath(const QString &path) {
#ifdef Q_OS_WIN
    QString native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    if (native.size() >= 230 && !native.startsWith(QStringLiteral("\\\\?\\"))) {
        if (native.startsWith(QStringLiteral("\\\\"))) {
            return QStringLiteral("\\\\?\\UNC\\") + native.mid(2);
        }
        return QStringLiteral("\\\\?\\") + native;
    }
    return native;
#else
    return path;
#endif
}

/// @brief Курсор читалка для бинарных пакетов
/// @param src исходный массив
/// @param pos позиция курсора
/// @param out выходная переменная, куда записывается прочитанное значение
template <typename T> bool readLe(const QByteArray &src, int &pos, T &out) {
    if (pos < 0 || pos + static_cast<int>(sizeof(T)) > src.size())
        return false;
    std::memcpy(&out, src.constData() + pos, sizeof(T));
    pos += static_cast<int>(sizeof(T));
    return true;
}

/// @brief Вспомогательный метод для редактирования имени временого файла
QString sanitizeSenderTag(const QString &raw) {
    QString out;
    out.reserve(std::min<qsizetype>(raw.size(), 24));
    for (QChar ch : raw) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('-') || ch == QLatin1Char('_')) {
            out.append(ch);
            if (out.size() >= 20)
                break;
        }
    }
    return out.isEmpty() ? QStringLiteral("peer") : out;
}

/// @brief Вспомогательный метод подборки уникального имени файла
QString pickUniqueFinalPath(const QString &desiredPath) {
    if (!QFileInfo::exists(desiredPath)) {
        return desiredPath;
    }
    const QFileInfo fi(desiredPath);
    const QString dir = fi.absolutePath();      ///< папка
    const QString base = fi.completeBaseName(); ///< имя без расширения
    const QString ext = fi.suffix();            ///< расширение

    for (int n = 2; n < 10000; ++n) {
        const QString name = ext.isEmpty() ? QStringLiteral("%1 (%2)").arg(base).arg(n)
                                           : QStringLiteral("%1 (%2).%3").arg(base).arg(n).arg(ext);
        const QString candidate = QDir(dir).filePath(name);
        if (!QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return QDir(dir).filePath(QStringLiteral("%1_%2%3")
                                  .arg(base)
                                  .arg(QDateTime::currentMSecsSinceEpoch())
                                  .arg(ext.isEmpty() ? QString() : (QStringLiteral(".") + ext)));
}

/// @brief Вспомогательный метод подборки уникального имени каталога
QString pickUniqueFolderPath(const QString &baseDir, const QString &folderName) {
    QString candidate = QDir(baseDir).filePath(folderName);
    if (!QFileInfo::exists(candidate)) {
        return candidate;
    }
    for (int n = 2; n < 10000; ++n) {
        candidate = QDir(baseDir).filePath(QStringLiteral("%1 (%2)").arg(folderName).arg(n));
        if (!QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return QDir(baseDir).filePath(QStringLiteral("%1_%2").arg(folderName).arg(QDateTime::currentMSecsSinceEpoch()));
}

/// @brief Асинхронный писатель чанков на диск
struct AsyncFileWriter {
    static constexpr size_t kMaxQueued = 6; ///< фиксированное максимальное количество блоков

    /// @brief Чанк
    struct Block {
        std::vector<uint8_t> buf; ///< сам буфер в памяти куда читается пакет
        size_t offset = 0;        ///< смещение внутри buf, чтобы пропустить заголовок
        size_t len = 0;           ///< количество байт которые нужно записать на диск
    };

    QFile *file = nullptr;
    std::mutex mtx;
    std::condition_variable cv;
    std::deque<Block> freeBlocks;
    std::deque<Block> writeQueue;
    bool stopRequested = false;
    bool writeFailed = false;
    uint64_t writtenTotal = 0;
    std::thread worker;

    void start(QFile *target) {
        stopAndJoin();
        file = target;
        stopRequested = false;
        writeFailed = false;
        writtenTotal = 0;
        freeBlocks.clear();
        writeQueue.clear();
        for (size_t i = 0; i < kMaxQueued; ++i) {
            Block b;
            b.buf.reserve(sizeof(ChunkHeader) + CHUNK_SIZE);
            freeBlocks.push_back(std::move(b));
        }

        worker = std::thread([this]() {
            while (true) {
                Block blk;
                {
                    std::unique_lock<std::mutex> lock(mtx);
                    cv.wait(lock, [this]() { return !writeQueue.empty() || stopRequested; });
                    if (writeQueue.empty())
                        break;
                    blk = std::move(writeQueue.front());
                    writeQueue.pop_front();
                }

                if (!writeFailed && file && file->isOpen() && blk.len > 0) {
                    const qint64 w = file->write(reinterpret_cast<const char *>(blk.buf.data() + blk.offset),
                                                 static_cast<qint64>(blk.len));
                    if (w != static_cast<qint64>(blk.len)) {
                        writeFailed = true;
                    } else {
                        writtenTotal += static_cast<uint64_t>(w);
                    }
                }

                {
                    std::lock_guard<std::mutex> lock(mtx);
                    freeBlocks.push_back(std::move(blk));
                }
                cv.notify_all();
            }
        });
    }

    Block acquireBlock(size_t requiredSize) {
        std::unique_lock<std::mutex> lock(mtx);
        cv.wait(lock, [this]() { return !freeBlocks.empty(); });
        Block b = std::move(freeBlocks.front());
        freeBlocks.pop_front();
        if (b.buf.size() < requiredSize) {
            b.buf.resize(requiredSize);
        }
        return b;
    }

    void enqueueBlock(Block &&b) {
        {
            std::lock_guard<std::mutex> lock(mtx);
            writeQueue.push_back(std::move(b));
        }
        cv.notify_all();
    }

    void releaseUnused(Block &&b) {
        {
            std::lock_guard<std::mutex> lock(mtx);
            freeBlocks.push_back(std::move(b));
        }
        cv.notify_all();
    }

    void stopAndJoin() {
        if (worker.joinable()) {
            {
                std::lock_guard<std::mutex> lock(mtx);
                stopRequested = true;
            }
            cv.notify_all();
            worker.join();
        }
    }

    ~AsyncFileWriter() { stopAndJoin(); }
};

} // namespace

Server::Server(QObject *parent) : QObject(parent) {
#ifdef Q_OS_ANDROID
    m_downloadFolder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/incoming");
#else
    QString defaultDownloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (defaultDownloads.isEmpty()) {
        defaultDownloads =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/Downloads");
    }
    m_downloadFolder = defaultDownloads;
#endif
    m_tcpServer = new InternalTcpServer(this);
}

Server::~Server() {
    stop();
}

bool Server::start(int port) {
    if (m_isRunning.load()) {
        return true;
    }

    bool bound = false;
    for (int p = port; p <= port + 15; ++p) {
        if (m_tcpServer->listen(QHostAddress::AnyIPv4, static_cast<quint16>(p))) {
            m_port = p;
            bound = true;
            break;
        }
    }

    if (!bound) {
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("SERVER"), QStringLiteral("ERROR"), getLocalIpAddress(),
            QStringLiteral("Не удалось запустить TCP-сервер на портах %1..%2").arg(port).arg(port + 15));
        emit logMessage(QStringLiteral("Не удалось привязать сокет ни к одному порту диапазона"));
        return false;
    }

    m_isRunning.store(true);
    WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("SERVER"), QStringLiteral("SUCCESS"),
                                                getLocalIpAddress(),
                                                QStringLiteral("TCP-сервер запущен на порту %1").arg(m_port));
    emit logMessage(QStringLiteral("Сервер запущен на порту %1").arg(m_port));
    return true;
}

void Server::stop() {
    if (!m_isRunning.load()) {
        return;
    }

    m_isRunning.store(false);
    if (m_tcpServer && m_tcpServer->isListening()) {
        m_tcpServer->close();
    }

    WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("SERVER"), QStringLiteral("INFO"), getLocalIpAddress(),
                                                QStringLiteral("TCP-сервер остановлен (порт %1)").arg(m_port));
    emit logMessage(QStringLiteral("Сервер остановлен"));
}

QString Server::getLocalIpAddress() {
    const QList<QNetworkInterface> ifaces = QNetworkInterface::allInterfaces();
    QString fallback = QStringLiteral("127.0.0.1");

    for (const auto &iface : ifaces) {
        if (!(iface.flags() & QNetworkInterface::IsUp) || !(iface.flags() & QNetworkInterface::IsRunning) ||
            (iface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        const QString name = iface.humanReadableName().toLower();
        if (name.contains("wsl") || name.contains("hyper-v") || name.contains("vethernet") ||
            name.contains("virtual") || name.contains("docker") || name.contains("rmnet")) {
            continue;
        }
        for (const auto &entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() == QAbstractSocket::IPv4Protocol && !addr.isLoopback()) {
                const QString str = addr.toString();
                if (str.startsWith("192.168.") || str.startsWith("10.")) {
                    return str;
                }
                if (!str.startsWith("172.") && !str.startsWith("169.254.")) {
                    fallback = str;
                }
            }
        }
    }
    return fallback;
}

void Server::handleClientDescriptor(qintptr socketDescriptor) {
    QTcpSocket socket;
    if (!socket.setSocketDescriptor(socketDescriptor)) {
        return;
    }
    tuneServerSocket(socket);

    QString clientIp = socket.peerAddress().toString();
    if (clientIp.startsWith(QStringLiteral("::ffff:"))) {
        clientIp = clientIp.mid(7);
    }

    emit clientConnected(clientIp);
    WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("NETWORK"), QStringLiteral("INFO"), clientIp,
                                                QStringLiteral("Входящее TCP-подключение клиента"));

    QFile targetFile;
    AsyncFileWriter asyncWriter;
    uint64_t expectedFileSize = 0;
    uint64_t currentReceivedBytes = 0;
    QString currentFileName;
    QString currentSenderName;
    QString currentSenderDeviceId;
    QString currentTargetPath;
    QString currentPartPath;
    uint64_t currentTransferId = 0;
    bool transferSessionOpen = false;
    QElapsedTimer uiProgressTimer;
    std::vector<uint8_t> controlPayload;

    auto releaseActivePart = [&]() {
        if (!currentPartPath.isEmpty()) {
            std::lock_guard<std::mutex> lock(m_pathMutex);
            m_activePartPaths.erase(currentPartPath);
        }
    };

    // Состояние потокового приёма каталога (FolderSendRequest .. FolderTransferEnd)
    bool folderActive = false;
    QString folderName;
    QString folderRootPath;
    QString folderSenderName;
    QString folderSenderDeviceId;
    uint64_t folderExpectedBytes = 0;
    uint64_t folderReceivedBytes = 0;
    uint32_t folderExpectedFiles = 0;
    uint32_t folderVerifiedFiles = 0;
    uint32_t folderCorruptedFiles = 0;
    QCryptographicHash folderRootHasher(QCryptographicHash::Sha256);

    QFile folderCurrentFile;
    QString folderCurrentRelPath;
    QString folderCurrentFinalPath;
    QString folderCurrentPartPath;
    QCryptographicHash folderFileHasher(QCryptographicHash::Sha256);

    while (m_isRunning.load() && socket.state() == QAbstractSocket::ConnectedState) {
        PacketHeader header{};
        if (!receiveExact(socket, &header, sizeof(header), m_isRunning)) {
            break;
        }

        if (header.magic != PROTOCOL_MAGIC || header.payloadSize > MAX_PACKET_PAYLOAD) {
            break;
        }

        // Быстрый путь для FileDataChunk: читаем напрямую в переиспользуемый блок AsyncFileWriter (0 аллокаций!)
        if (header.type == PacketType::FileDataChunk) {
            if (!targetFile.isOpen())
                break;
            if (header.payloadSize == 0)
                continue;
            auto blk = asyncWriter.acquireBlock(static_cast<size_t>(header.payloadSize));
            if (!receiveExact(socket, blk.buf.data(), static_cast<size_t>(header.payloadSize), m_isRunning)) {
                asyncWriter.releaseUnused(std::move(blk));
                break;
            }
            if (targetFile.isOpen() && header.payloadSize >= sizeof(ChunkHeader)) {
                ChunkHeader ch{};
                std::memcpy(&ch, blk.buf.data(), sizeof(ChunkHeader));
                const size_t avail = static_cast<size_t>(header.payloadSize) - sizeof(ChunkHeader);
                const size_t dataLen = std::min<size_t>(ch.chunkSize, avail);
                blk.offset = sizeof(ChunkHeader);
                blk.len = dataLen;
                asyncWriter.enqueueBlock(std::move(blk));

                currentReceivedBytes += static_cast<uint64_t>(dataLen);
                if (uiProgressTimer.elapsed() >= 80 || currentReceivedBytes >= expectedFileSize) {
                    emit fileTransferProgress(currentFileName, currentReceivedBytes, expectedFileSize);
                    if (transferSessionOpen) {
                        emit transferSessionProgress(currentTransferId, currentFileName, currentReceivedBytes,
                                                     expectedFileSize);
                    }
                    uiProgressTimer.restart();
                }
            } else {
                asyncWriter.releaseUnused(std::move(blk));
            }
            continue;
        }

        controlPayload.resize(static_cast<size_t>(header.payloadSize));
        if (header.payloadSize > 0) {
            if (!receiveExact(socket, controlPayload.data(), controlPayload.size(), m_isRunning)) {
                break;
            }
        }
        const auto &payload = controlPayload;

        if (header.type == PacketType::FileSendRequest) {
            if (payload.size() >= sizeof(FileInfoPayload) - 24) {
                FileInfoPayload info{};
                std::memcpy(&info, payload.data(), std::min(payload.size(), sizeof(info)));

                currentFileName = QFileInfo(QString::fromUtf8(info.fileName)).fileName();
                if (currentFileName.isEmpty())
                    currentFileName = QStringLiteral("received_file");
                expectedFileSize = info.fileSize;
                currentReceivedBytes = 0;
                currentSenderName = QString::fromUtf8(info.senderName);
                currentSenderDeviceId = QString::fromUtf8(info.senderDeviceId);
                const QString &sender = currentSenderName;

                bool accepted = true;
                if (!m_quickSave && m_confirmCallback) {
                    accepted =
                        m_confirmCallback(currentFileName, expectedFileSize, sender, clientIp, currentSenderDeviceId);
                }

                // Поддержка докачки (Resume) + защита от коллизий при одновременном приёме от разных отправителей:
                // каждый отправитель пишет в свой изолированный .wdpart, а при совпадении имён файл получает суффикс
                // (2), (3)...
                uint64_t resumeOffset = 0;
                uint64_t assignedTransferId = 0;
                if (accepted) {
                    releaseActivePart();
                    assignedTransferId = m_nextTransferId.fetch_add(1);
                    const QString senderTag =
                        sanitizeSenderTag(currentSenderDeviceId.isEmpty() ? clientIp : currentSenderDeviceId);

                    std::lock_guard<std::mutex> lock(m_pathMutex);
                    QDir().mkpath(m_downloadFolder);
                    currentTargetPath = QDir(m_downloadFolder).filePath(currentFileName);

                    const QString scopedPart =
                        QDir(m_downloadFolder).filePath(QStringLiteral("%1.%2.wdpart").arg(currentFileName, senderTag));
                    const QString legacyPart = currentTargetPath + QStringLiteral(".wdpart");

                    QString chosenPart;
                    if (m_activePartPaths.count(scopedPart) == 0 && QFileInfo::exists(scopedPart)) {
                        chosenPart = scopedPart;
                    } else if (m_activePartPaths.count(legacyPart) == 0 && QFileInfo::exists(legacyPart)) {
                        chosenPart = legacyPart;
                    } else if (m_activePartPaths.count(scopedPart) == 0) {
                        chosenPart = scopedPart;
                    } else {
                        // Тот же отправитель параллельно шлёт одноимённый файл — выделяем отдельный .wdpart
                        chosenPart = QDir(m_downloadFolder)
                                         .filePath(QStringLiteral("%1.%2.%3.wdpart")
                                                       .arg(currentFileName, senderTag)
                                                       .arg(assignedTransferId));
                    }

                    currentPartPath = chosenPart;
                    m_activePartPaths.insert(currentPartPath);

                    QFileInfo partFi(currentPartPath);
                    if (partFi.exists() && partFi.isFile()) {
                        const uint64_t partSz = static_cast<uint64_t>(std::max<qint64>(0, partFi.size()));
                        if (partSz > 0 && partSz < expectedFileSize) {
                            resumeOffset = partSz;
                        }
                    }
                }

                Packet resp(PacketType::FileSendResponse);
                resp.header.reserved = accepted ? 1 : 0;
                FileSendResponsePayload respPayload{};
                respPayload.resumeOffset = resumeOffset;
                resp.setPayload({reinterpret_cast<const uint8_t *>(&respPayload), sizeof(respPayload)});
                auto respBytes = resp.serialize();
                sendAll(socket, respBytes.data(), respBytes.size());

                if (!accepted) {
                    WinDrop::Audit::AuditLogger::instance().log(
                        QStringLiteral("TRANSFER"), QStringLiteral("WARN"), clientIp,
                        QStringLiteral("Отклонён входящий файл «%1» от %2 (%3 байт)")
                            .arg(currentFileName, sender)
                            .arg(expectedFileSize));
                    break;
                }

                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("TRANSFER"), QStringLiteral("INFO"), clientIp,
                    resumeOffset > 0
                        ? QStringLiteral("Докачка файла «%1» от %2 с %3 / %4 байт")
                              .arg(currentFileName, sender)
                              .arg(resumeOffset)
                              .arg(expectedFileSize)
                        : QStringLiteral("Приём файла «%1» от %2 (%3 байт, %4)")
                              .arg(currentFileName, sender)
                              .arg(expectedFileSize)
                              .arg(m_quickSave ? QStringLiteral("Quick Save") : QStringLiteral("подтверждён")));

                currentTransferId = assignedTransferId;
                transferSessionOpen = true;
                emit fileTransferStarted(currentFileName, expectedFileSize, sender);
                emit transferSessionStarted(currentTransferId, currentFileName, expectedFileSize, sender);

                asyncWriter.stopAndJoin();
                if (targetFile.isOpen())
                    targetFile.close();
                targetFile.setFileName(currentPartPath);

                bool opened = false;
                if (resumeOffset > 0) {
                    opened =
                        targetFile.open(QIODevice::ReadWrite) && targetFile.seek(static_cast<qint64>(resumeOffset));
                    if (!opened) {
                        if (targetFile.isOpen())
                            targetFile.close();
                        resumeOffset = 0;
                    }
                }
                if (!opened) {
                    opened = targetFile.open(QIODevice::WriteOnly | QIODevice::Truncate);
                }
                if (!opened) {
                    // Фоллбэк в локальную папку приложения (актуально на Android без SAF-доступа)
                    releaseActivePart();
                    const QString fallbackDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                                                QStringLiteral("/Downloads");
                    std::lock_guard<std::mutex> lock(m_pathMutex);
                    QDir().mkpath(fallbackDir);
                    currentTargetPath = QDir(fallbackDir).filePath(currentFileName);
                    currentPartPath =
                        QDir(fallbackDir)
                            .filePath(QStringLiteral("%1.%2.wdpart").arg(currentFileName).arg(currentTransferId));
                    m_activePartPaths.insert(currentPartPath);
                    targetFile.setFileName(currentPartPath);
                    (void)targetFile.open(QIODevice::WriteOnly | QIODevice::Truncate);
                    resumeOffset = 0;
                }

                currentReceivedBytes = resumeOffset;
                if (resumeOffset > 0) {
                    emit fileTransferProgress(currentFileName, currentReceivedBytes, expectedFileSize);
                    emit transferSessionProgress(currentTransferId, currentFileName, currentReceivedBytes,
                                                 expectedFileSize);
                }
                uiProgressTimer.start();
                asyncWriter.start(&targetFile);
            }
        } else if (header.type == PacketType::FileTransferEnd) {
            asyncWriter.stopAndJoin();
            if (targetFile.isOpen()) {
                targetFile.flush();
                targetFile.close();

                // Атомарно переименовываем .wdpart в свободное итоговое имя файла (без перезаписи чужого файла)
                QString finalFileName = currentFileName;
                {
                    std::lock_guard<std::mutex> lock(m_pathMutex);
                    const QString uniqueTarget = pickUniqueFinalPath(currentTargetPath);
                    if (QFile::rename(currentPartPath, uniqueTarget)) {
                        currentTargetPath = uniqueTarget;
                        finalFileName = QFileInfo(uniqueTarget).fileName();
                    } else {
                        currentTargetPath = currentPartPath;
                    }
                    m_activePartPaths.erase(currentPartPath);
                }
                currentPartPath.clear();

                QString finalSavedPath = currentTargetPath;
                QString auditLocation = currentTargetPath;

#ifdef Q_OS_ANDROID
                QJniObject jSrc = QJniObject::fromString(currentTargetPath);
                QJniObject jName = QJniObject::fromString(finalFileName);
                QJniObject jUri =
                    QJniObject::callStaticObjectMethod("org/windrop/app/WinDropActivity", "saveToPublicDownloads",
                                                       "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                                                       jSrc.object<jstring>(), jName.object<jstring>());
                if (jUri.isValid()) {
                    const QString contentUri = jUri.toString();
                    if (!contentUri.isEmpty()) {
                        // Для изображений сохраняем локальную копию в кэше превью, чтобы Image в QML показывал их
                        // мгновенно
                        const QString ext = QFileInfo(finalFileName).suffix().toLower();
                        const bool isImg = (ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg") ||
                                            ext == QStringLiteral("png") || ext == QStringLiteral("webp") ||
                                            ext == QStringLiteral("gif") || ext == QStringLiteral("bmp"));
                        if (isImg) {
                            const QString previewDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
                                                       QStringLiteral("/img_previews");
                            QDir().mkpath(previewDir);
                            const QString previewPath = QDir(previewDir)
                                                            .filePath(QStringLiteral("%1_%2_%3")
                                                                          .arg(QDateTime::currentMSecsSinceEpoch())
                                                                          .arg(currentTransferId)
                                                                          .arg(finalFileName));
                            if (QFile::rename(currentTargetPath, previewPath)) {
                                finalSavedPath = previewPath;
                            } else {
                                QFile::remove(currentTargetPath);
                                finalSavedPath = contentUri;
                            }
                        } else {
                            QFile::remove(currentTargetPath);
                            finalSavedPath = contentUri;
                        }
                        auditLocation = QStringLiteral("Загрузки/WinDrop/%1").arg(finalFileName);
                    }
                }
#endif

                WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("TRANSFER"), QStringLiteral("SUCCESS"),
                                                            clientIp,
                                                            QStringLiteral("Файл «%1» успешно принят (%2 байт) → %3")
                                                                .arg(finalFileName)
                                                                .arg(expectedFileSize)
                                                                .arg(auditLocation));
                if (transferSessionOpen) {
                    emit transferSessionFinished(currentTransferId,
                                                 QStringLiteral("✓ Файл «%1» получен!").arg(finalFileName), true);
                    transferSessionOpen = false;
                }
                emit fileTransferCompleted(finalFileName, finalSavedPath, expectedFileSize);
                emit fileTransferCompletedFrom(finalFileName, finalSavedPath, expectedFileSize, currentSenderName,
                                               clientIp, currentSenderDeviceId);
            }
        } else if (header.type == PacketType::FolderSendRequest) {
            if (payload.size() >= sizeof(FolderInfoPayload)) {
                FolderInfoPayload info{};
                std::memcpy(&info, payload.data(), sizeof(info));

                folderName = QFileInfo(QString::fromUtf8(info.folderName)).fileName();
                if (folderName.isEmpty() || folderName == QStringLiteral(".") || folderName == QStringLiteral("..")) {
                    folderName = QStringLiteral("WinDrop_Folder");
                }
                folderExpectedBytes = info.totalBytes;
                folderReceivedBytes = 0;
                folderExpectedFiles = info.fileCount;
                folderVerifiedFiles = 0;
                folderCorruptedFiles = 0;
                folderSenderName = QString::fromUtf8(info.senderName);
                folderSenderDeviceId = QString::fromUtf8(info.senderDeviceId);
                folderRootHasher.reset();

                const QString confirmLabel = QStringLiteral("📁 %1 (%2 файлов)").arg(folderName).arg(info.fileCount);
                bool accepted = true;
                if (!m_quickSave && m_confirmCallback) {
                    accepted = m_confirmCallback(confirmLabel, folderExpectedBytes, folderSenderName, clientIp,
                                                 folderSenderDeviceId);
                }

                Packet resp(PacketType::FolderSendResponse);
                resp.header.reserved = accepted ? 1 : 0;
                auto respBytes = resp.serialize();
                sendAll(socket, respBytes.data(), respBytes.size());

                if (!accepted) {
                    WinDrop::Audit::AuditLogger::instance().log(
                        QStringLiteral("TRANSFER"), QStringLiteral("WARN"), clientIp,
                        QStringLiteral("Отклонён входящий каталог «%1» от %2 (%3 файлов, %4 байт)")
                            .arg(folderName, folderSenderName)
                            .arg(info.fileCount)
                            .arg(folderExpectedBytes));
                    break;
                }

#ifdef Q_OS_ANDROID
                const QString baseFolderDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                                              QStringLiteral("/WinDrop_Folders");
#else
                const QString baseFolderDir = m_downloadFolder;
#endif
                {
                    std::lock_guard<std::mutex> lock(m_pathMutex);
                    QDir().mkpath(baseFolderDir);
                    folderRootPath = pickUniqueFolderPath(baseFolderDir, folderName);
                    folderName = QFileInfo(folderRootPath).fileName();
                    QDir().mkpath(toWinLongWritePath(folderRootPath));
                }
                folderActive = true;

                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("TRANSFER"), QStringLiteral("INFO"), clientIp,
                    QStringLiteral("Приём каталога «%1» от %2 (%3 файлов, %4 байт)")
                        .arg(folderName, folderSenderName)
                        .arg(info.fileCount)
                        .arg(folderExpectedBytes));

                currentTransferId = m_nextTransferId.fetch_add(1);
                transferSessionOpen = true;
                const QString actualLabel = QStringLiteral("📁 %1 (%2 файлов)").arg(folderName).arg(info.fileCount);
                emit fileTransferStarted(actualLabel, std::max<uint64_t>(1, folderExpectedBytes), folderSenderName);
                emit transferSessionStarted(currentTransferId, actualLabel, std::max<uint64_t>(1, folderExpectedBytes),
                                            folderSenderName);
                uiProgressTimer.start();
            }
        } else if (header.type == PacketType::FolderDirEntry) {
            if (folderActive && !payload.empty()) {
                const QString rel = sanitizeRelativePath(QString::fromUtf8(
                    reinterpret_cast<const char *>(payload.data()), static_cast<int>(payload.size())));
                if (!rel.isEmpty()) {
                    const QString absDir = QDir(folderRootPath).filePath(rel);
                    QDir().mkpath(toWinLongWritePath(absDir));
                }
            }
        } else if (header.type == PacketType::FolderSmallBatch) {
            if (folderActive && payload.size() >= 1) {
                const bool isCompressed = (payload[0] == 1);
                QByteArray rawBatch;
                if (isCompressed) {
                    rawBatch = qUncompress(payload.data() + 1, static_cast<int>(payload.size() - 1));
                } else {
                    rawBatch = QByteArray(reinterpret_cast<const char *>(payload.data() + 1),
                                          static_cast<int>(payload.size() - 1));
                }

                int pos = 0;
                uint32_t itemCount = 0;
                if (readLe<uint32_t>(rawBatch, pos, itemCount)) {
                    for (uint32_t i = 0; i < itemCount; ++i) {
                        uint16_t pathLen = 0;
                        if (!readLe<uint16_t>(rawBatch, pos, pathLen) || pos + pathLen > rawBatch.size())
                            break;
                        const QByteArray relUtf8 = rawBatch.mid(pos, pathLen);
                        pos += pathLen;

                        uint32_t fileSize = 0;
                        if (!readLe<uint32_t>(rawBatch, pos, fileSize) ||
                            pos + 32 + static_cast<int>(fileSize) > rawBatch.size())
                            break;
                        const QByteArray expectedHash = rawBatch.mid(pos, 32);
                        pos += 32;
                        const QByteArray fileData = rawBatch.mid(pos, static_cast<int>(fileSize));
                        pos += static_cast<int>(fileSize);

                        const QString safeRel = sanitizeRelativePath(QString::fromUtf8(relUtf8));
                        if (safeRel.isEmpty()) {
                            ++folderCorruptedFiles;
                            continue;
                        }

                        const QByteArray actualHash = QCryptographicHash::hash(fileData, QCryptographicHash::Sha256);
                        if (actualHash != expectedHash) {
                            ++folderCorruptedFiles;
                            WinDrop::Audit::AuditLogger::instance().log(
                                QStringLiteral("TRANSFER"), QStringLiteral("ERROR"), clientIp,
                                QStringLiteral("Ошибка SHA-256 файла «%1» в каталоге «%2»").arg(safeRel, folderName));
                            continue;
                        }

                        const QString finalAbs = QDir(folderRootPath).filePath(safeRel);
                        const QString longFinal = toWinLongWritePath(finalAbs);
                        const QString longPart = longFinal + QStringLiteral(".wdpart");
                        QDir().mkpath(toWinLongWritePath(QFileInfo(finalAbs).absolutePath()));

                        QFile outF(longPart);
                        if (outF.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                            const qint64 written = fileData.isEmpty() ? 0 : outF.write(fileData);
                            outF.close();
                            if (written == fileData.size()) {
                                QFile::remove(longFinal);
                                if (QFile::rename(longPart, longFinal)) {
                                    ++folderVerifiedFiles;
                                    folderRootHasher.addData(relUtf8);
                                    folderRootHasher.addData(QByteArrayView("|", 1));
                                    folderRootHasher.addData(actualHash);
                                } else {
                                    QFile::remove(longPart);
                                    ++folderCorruptedFiles;
                                }
                            } else {
                                QFile::remove(longPart);
                                ++folderCorruptedFiles;
                            }
                        } else {
                            ++folderCorruptedFiles;
                        }

                        folderReceivedBytes += fileSize;
                    }
                }

                if (uiProgressTimer.elapsed() >= 80) {
                    const uint64_t denom = std::max<uint64_t>(1, folderExpectedBytes);
                    const QString dirLabel = QStringLiteral("📁 %1 (%2/%3)")
                                                 .arg(folderName)
                                                 .arg(folderVerifiedFiles)
                                                 .arg(folderExpectedFiles);
                    emit fileTransferProgress(dirLabel, std::min(folderReceivedBytes, denom), denom);
                    if (transferSessionOpen) {
                        emit transferSessionProgress(currentTransferId, dirLabel, std::min(folderReceivedBytes, denom),
                                                     denom);
                    }
                    uiProgressTimer.restart();
                }
            }
        } else if (header.type == PacketType::FolderFileBegin) {
            if (folderActive && payload.size() >= sizeof(FolderFileBeginHeader)) {
                if (folderCurrentFile.isOpen()) {
                    folderCurrentFile.close();
                    QFile::remove(folderCurrentPartPath);
                }
                FolderFileBeginHeader bh{};
                std::memcpy(&bh, payload.data(), sizeof(bh));
                if (sizeof(bh) + bh.pathLen <= payload.size()) {
                    const QByteArray relUtf8(reinterpret_cast<const char *>(payload.data() + sizeof(bh)), bh.pathLen);
                    const QString safeRel = sanitizeRelativePath(QString::fromUtf8(relUtf8));
                    if (!safeRel.isEmpty()) {
                        folderCurrentRelPath = QString::fromUtf8(relUtf8);
                        const QString finalAbs = QDir(folderRootPath).filePath(safeRel);
                        folderCurrentFinalPath = toWinLongWritePath(finalAbs);
                        folderCurrentPartPath = folderCurrentFinalPath + QStringLiteral(".wdpart");
                        QDir().mkpath(toWinLongWritePath(QFileInfo(finalAbs).absolutePath()));

                        folderCurrentFile.setFileName(folderCurrentPartPath);
                        (void)folderCurrentFile.open(QIODevice::WriteOnly | QIODevice::Truncate);
                        folderFileHasher.reset();
                    }
                }
            }
        } else if (header.type == PacketType::FolderFileChunk) {
            if (folderActive && folderCurrentFile.isOpen() && payload.size() >= sizeof(FolderChunkHeader)) {
                FolderChunkHeader ch{};
                std::memcpy(&ch, payload.data(), sizeof(ch));
                const size_t avail = payload.size() - sizeof(ch);
                const size_t pLen = std::min<size_t>(ch.payloadSize, avail);
                const uint8_t *pPtr = payload.data() + sizeof(ch);

                if (ch.compressed == 1) {
                    const QByteArray raw = qUncompress(pPtr, static_cast<int>(pLen));
                    if (!raw.isEmpty()) {
                        folderFileHasher.addData(raw);
                        folderCurrentFile.write(raw);
                        folderReceivedBytes += static_cast<uint64_t>(raw.size());
                    }
                } else {
                    folderFileHasher.addData(
                        QByteArrayView(reinterpret_cast<const char *>(pPtr), static_cast<qsizetype>(pLen)));
                    folderCurrentFile.write(reinterpret_cast<const char *>(pPtr), static_cast<qint64>(pLen));
                    folderReceivedBytes += static_cast<uint64_t>(pLen);
                }

                if (uiProgressTimer.elapsed() >= 80) {
                    const uint64_t denom = std::max<uint64_t>(1, folderExpectedBytes);
                    const QString dirLabel = QStringLiteral("📁 %1 (%2/%3)")
                                                 .arg(folderName)
                                                 .arg(folderVerifiedFiles)
                                                 .arg(folderExpectedFiles);
                    emit fileTransferProgress(dirLabel, std::min(folderReceivedBytes, denom), denom);
                    if (transferSessionOpen) {
                        emit transferSessionProgress(currentTransferId, dirLabel, std::min(folderReceivedBytes, denom),
                                                     denom);
                    }
                    uiProgressTimer.restart();
                }
            }
        } else if (header.type == PacketType::FolderFileEnd) {
            if (folderActive && payload.size() >= sizeof(FolderFileEndPayload)) {
                FolderFileEndPayload ef{};
                std::memcpy(&ef, payload.data(), sizeof(ef));

                if (folderCurrentFile.isOpen()) {
                    if (static_cast<uint64_t>(folderCurrentFile.pos()) != ef.fileSize) {
                        folderCurrentFile.resize(static_cast<qint64>(ef.fileSize));
                    }
                    folderCurrentFile.flush();
                    folderCurrentFile.close();

                    const QByteArray actualHash = folderFileHasher.result();
                    const QByteArray expectedHash(reinterpret_cast<const char *>(ef.sha256), 32);
                    if (actualHash == expectedHash) {
                        QFile::remove(folderCurrentFinalPath);
                        if (QFile::rename(folderCurrentPartPath, folderCurrentFinalPath)) {
                            ++folderVerifiedFiles;
                            const QByteArray relUtf8 = folderCurrentRelPath.toUtf8();
                            folderRootHasher.addData(relUtf8);
                            folderRootHasher.addData(QByteArrayView("|", 1));
                            folderRootHasher.addData(actualHash);
                        } else {
                            QFile::remove(folderCurrentPartPath);
                            ++folderCorruptedFiles;
                        }
                    } else {
                        QFile::remove(folderCurrentPartPath);
                        ++folderCorruptedFiles;
                        WinDrop::Audit::AuditLogger::instance().log(
                            QStringLiteral("TRANSFER"), QStringLiteral("ERROR"), clientIp,
                            QStringLiteral("Ошибка SHA-256 крупного файла «%1» в каталоге «%2»")
                                .arg(folderCurrentRelPath, folderName));
                    }
                } else {
                    ++folderCorruptedFiles;
                }
            }
        } else if (header.type == PacketType::FolderTransferEnd) {
            if (folderActive && payload.size() >= sizeof(FolderTransferEndPayload)) {
                FolderTransferEndPayload endP{};
                std::memcpy(&endP, payload.data(), sizeof(endP));

                const QByteArray actualRootHash = folderRootHasher.result();
                const QByteArray expectedRootHash(reinterpret_cast<const char *>(endP.rootSha256), 32);
                const bool rootMatch = (folderCorruptedFiles == 0 && actualRootHash == expectedRootHash);

                FolderVerifyResultPayload res{};
                res.verifiedFiles = folderVerifiedFiles;
                res.corruptedFiles = folderCorruptedFiles;
                res.rootHashMatch = rootMatch ? 1 : 0;

                Packet resPkt(PacketType::FolderVerifyResult);
                resPkt.setPayload({reinterpret_cast<const uint8_t *>(&res), sizeof(res)});
                const auto resBytes = resPkt.serialize();
                sendAll(socket, resBytes.data(), resBytes.size());

                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("TRANSFER"), rootMatch ? QStringLiteral("SUCCESS") : QStringLiteral("WARN"),
                    clientIp,
                    QStringLiteral("Каталог «%1» принят (%2 файлов, повреждено: %3, SHA-256: %4) → %5")
                        .arg(folderName)
                        .arg(folderVerifiedFiles)
                        .arg(folderCorruptedFiles)
                        .arg(rootMatch ? QStringLiteral("OK") : QStringLiteral("MISMATCH"), folderRootPath));

                if (transferSessionOpen) {
                    const QString integrityTag = (folderCorruptedFiles == 0 && rootMatch)
                                                     ? QStringLiteral("SHA-256 ✓")
                                                     : QStringLiteral("повреждено: %1").arg(folderCorruptedFiles);
                    emit transferSessionFinished(currentTransferId,
                                                 QStringLiteral("✓ Каталог «%1» получен (%2 файлов • %3)")
                                                     .arg(folderName)
                                                     .arg(folderVerifiedFiles)
                                                     .arg(integrityTag),
                                                 true);
                    transferSessionOpen = false;
                }

                emit folderTransferCompletedFrom(folderName, folderRootPath, folderReceivedBytes, folderVerifiedFiles,
                                                 folderCorruptedFiles, rootMatch, folderSenderName, clientIp,
                                                 folderSenderDeviceId);

                folderActive = false;
            }
        } else if (header.type == PacketType::TextMessage) {
            if (payload.size() >= sizeof(TextMessagePayload) - 24) {
                TextMessagePayload msg{};
                std::memcpy(&msg, payload.data(), std::min(payload.size(), sizeof(msg)));
                const QString senderStr = QString::fromUtf8(msg.sender);
                const QString textStr = QString::fromUtf8(msg.text);
                const QString senderDevId = QString::fromUtf8(msg.senderDeviceId);
                const bool isBroadcast = (header.targetMode == TargetMode::Broadcast);
                const QString modeStr =
                    isBroadcast
                        ? QStringLiteral("Broadcast")
                        : (header.targetMode == TargetMode::Group ? QStringLiteral("Group") : QStringLiteral("Direct"));

                WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("MESSAGE"), QStringLiteral("SUCCESS"),
                                                            senderDevId.isEmpty() ? clientIp : senderDevId,
                                                            QStringLiteral("Входящее сообщение от %1 [%2, %3 байт]")
                                                                .arg(senderStr, modeStr)
                                                                .arg(textStr.toUtf8().size()));
                emit textMessageReceived(senderStr, textStr, isBroadcast);
                emit textMessageReceivedFrom(senderStr, clientIp, senderDevId, textStr, isBroadcast);
            }
        } else if (header.type == PacketType::Disconnect) {
            break;
        }
    }

    asyncWriter.stopAndJoin();
    if (folderCurrentFile.isOpen()) {
        folderCurrentFile.close();
        QFile::remove(folderCurrentPartPath);
    }
    if (targetFile.isOpen()) {
        targetFile.close();
    }
    releaseActivePart();
    if (transferSessionOpen) {
        emit transferSessionFinished(currentTransferId, QStringLiteral("Передача прервана (сохранено для докачки)"),
                                     false);
        transferSessionOpen = false;
    }

    socket.disconnectFromHost();
    emit clientDisconnected(clientIp);
}

} // namespace WinDrop::Net
