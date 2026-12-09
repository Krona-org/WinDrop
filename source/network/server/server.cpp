#include "server.h"
#include "audit.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QMetaObject>
#include <QNetworkInterface>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QThread>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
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

#ifdef Q_OS_ANDROID
bool isPublicExternalPath(const QString &p) {
    return p.startsWith(QStringLiteral("/storage/")) || p.startsWith(QStringLiteral("/sdcard/"));
}

QString runAndroidExportOnQtThread(QObject *targetObj, const std::function<QString()> &fn) {
    if (!targetObj || QCoreApplication::closingDown()) {
        return QStringLiteral("ERR|Qt application is closing");
    }
    if (QThread::currentThread() == targetObj->thread()) {
        return fn();
    }
    QString result;
    const bool invoked = QMetaObject::invokeMethod(
        targetObj, [&result, &fn]() { result = fn(); }, Qt::BlockingQueuedConnection);
    if (!invoked) {
        return QStringLiteral("ERR|invokeMethod(BlockingQueuedConnection) failed");
    }
    return result;
}

QString resolveAndroidPublicWinDropDir(QObject *targetObj) {
    return runAndroidExportOnQtThread(targetObj, []() -> QString {
        QJniEnvironment jniEnv;
        const jboolean granted = QJniObject::callStaticMethod<jboolean>(
            "org/windrop/app/WinDropActivity", "hasAllFilesAccess", "()Z");
        if (jniEnv.checkAndClearExceptions() || !granted) {
            return QString();
        }
        QJniObject jDir = QJniObject::callStaticObjectMethod(
            "org/windrop/app/WinDropActivity", "getPublicWinDropDir", "()Ljava/lang/String;");
        if (jniEnv.checkAndClearExceptions() || !jDir.isValid()) {
            return QString();
        }
        return jDir.toString();
    });
}

void scanAndroidMediaPath(QObject *targetObj, const QString &path, bool isDir) {
    (void)runAndroidExportOnQtThread(targetObj, [&path, isDir]() -> QString {
        QJniEnvironment jniEnv;
        QJniObject ctx = QNativeInterface::QAndroidApplication::context();
        QJniObject jPath = QJniObject::fromString(path);
        QJniObject::callStaticMethod<void>(
            "org/windrop/app/WinDropActivity",
            isDir ? "scanMediaFolder" : "scanMediaFile",
            "(Landroid/content/Context;Ljava/lang/String;)V",
            ctx.object<jobject>(), jPath.object<jstring>());
        jniEnv.checkAndClearExceptions();
        return QString();
    });
}

QString exportFileToAndroidPublicStorage(QObject *targetObj, const QString &srcPath, const QString &fileName) {
    return runAndroidExportOnQtThread(targetObj, [&srcPath, &fileName]() -> QString {
        QJniEnvironment jniEnv;
        QJniObject ctx = QNativeInterface::QAndroidApplication::context();
        QJniObject jSrc = QJniObject::fromString(srcPath);
        QJniObject jName = QJniObject::fromString(fileName);
        QJniObject jRes = QJniObject::callStaticObjectMethod(
            "org/windrop/app/WinDropActivity", "saveFileToPublicStorage",
            "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
            ctx.object<jobject>(), jSrc.object<jstring>(), jName.object<jstring>());
        if (jniEnv.checkAndClearExceptions()) {
            return QStringLiteral("ERR|JNI exception in saveFileToPublicStorage");
        }
        if (!jRes.isValid()) {
            return QStringLiteral("ERR|Invalid QJniObject from saveFileToPublicStorage");
        }
        return jRes.toString();
    });
}

QString exportFolderToAndroidPublicStorage(QObject *targetObj, const QString &dirPath, const QString &folderName) {
    return runAndroidExportOnQtThread(targetObj, [&dirPath, &folderName]() -> QString {
        QJniEnvironment jniEnv;
        QJniObject ctx = QNativeInterface::QAndroidApplication::context();
        QJniObject jDir = QJniObject::fromString(dirPath);
        QJniObject jFolder = QJniObject::fromString(folderName);
        QJniObject jRes = QJniObject::callStaticObjectMethod(
            "org/windrop/app/WinDropActivity", "exportFolderToPublicStorage",
            "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
            ctx.object<jobject>(), jDir.object<jstring>(), jFolder.object<jstring>());
        if (jniEnv.checkAndClearExceptions()) {
            return QStringLiteral("ERR|JNI exception in exportFolderToPublicStorage");
        }
        if (!jRes.isValid()) {
            return QStringLiteral("ERR|Invalid QJniObject from exportFolderToPublicStorage");
        }
        return jRes.toString();
    });
}
#endif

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

    /// @brief Метод запуска фонового потока записи в файл
    void start(QFile *target) {
        stopAndJoin();         // отстанавливает предыдущий поток записи
        file = target;         // выбираем целевой файл
        stopRequested = false; // сбрасываем флаг запросов
        writeFailed = false;   // сбрасываем флаг ошибок записи
        writtenTotal = 0;      // сбрасываем общий счетчик количества записанных байтов
        freeBlocks.clear();    // освобождаем очередь всех чанков
        writeQueue.clear();    // освобождаем очередь чтения

        while (freeBlocks.size() < kMaxQueued) {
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

                lockAndNotify([&]() { freeBlocks.push_back(std::move(blk)); });
            }
        });
    }

    /// @brief Метод взятия свободного блока из пула
    Block acquireBlock(size_t requiredSize) {
        std::unique_lock<std::mutex> lock(mtx);                  // добавляем блокировку
        cv.wait(lock, [this]() { return !freeBlocks.empty(); }); // ждем пока в пуле freeBlocks появится свободный блок
        Block b = std::move(freeBlocks.front());                 // переносим свободный блок
        freeBlocks.pop_front();                                  // убираем взятый блок из пула
        if (b.buf.size() < requiredSize) {
            b.buf.resize(requiredSize);
        }
        return b; // возвращаем свободный чистый блок
    }

    /// @brief Метод добавления блока в очередь
    void enqueueBlock(Block &&b) {
        lockAndNotify([&]() { writeQueue.push_back(std::move(b)); });
    }

    /// @brief Метод возврата свободног блока из очереди
    void releaseUnused(Block &&b) {
        lockAndNotify([&]() { freeBlocks.push_back(std::move(b)); });
    }

    /// @brief Метод остановки и ожидания других блоков
    void stopAndJoin() {
        if (worker.joinable()) {
            if (worker.joinable())
                lockAndNotify([&]() { stopRequested = true; });
            worker.join();
        }
    }

    template <typename Fn> void lockAndNotify(Fn &&fn) {
        {
            std::lock_guard<std::mutex> lock(mtx);
            fn();
        }
        cv.notify_all();
    }
    ~AsyncFileWriter() { stopAndJoin(); }
};

} // namespace

Server::Server(QObject *parent) : QObject(parent) {
#ifdef Q_OS_ANDROID
    const QString pubDir = resolveAndroidPublicWinDropDir(this);
    m_downloadFolder = !pubDir.isEmpty()
                           ? pubDir
                           : (QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/incoming"));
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

namespace {

/// @brief Состояние приема одиночного файла
struct FileTransferState {
    QFile targetFile;            ///< открытый файл куда пишутся чанки
    AsyncFileWriter asyncWriter; ///< асинхронный писатель чанков на диск
    uint64_t expectedBytes = 0;  ///< ожидаемый размер байтов
    uint64_t receivedBytes = 0;  ///< полученный размер байтов
    QString fileName;            ///< имя файла
    QString senderName;          ///< имя отправителя
    QString senderDeviceId;      ///< ip-адрес устройства отправителя
    QString targetPath;          ///< целевой путь на диске
    QString partPath;            ///< путь к временному файлу
};

/// @brief Сосотяние приема каталога
struct FolderTransferState {
    bool active = false;         ///< флаг приема каталога
    QString name;                ///< имя каталога
    QString rootPath;            ///< корневой путь сохранения на диске
    QString senderName;          ///< имя отправителя
    QString senderDeviceId;      ///< ip-адрес устройства отправителя
    uint64_t expectedBytes = 0;  ///< ожидаемый размер байтов
    uint64_t receivedBytes = 0;  ///< полученный размер байтов
    uint32_t expectedFiles = 0;  ///< ожидаемое количество файлов
    uint32_t verifiedFiles = 0;  ///< принятый объем файлов
    uint32_t corruptedFiles = 0; ///< счетчик поврежденных файлов
    QCryptographicHash rootHasher{
        QCryptographicHash::Sha256}; ///< хэшер SHA-256 для проверки целостности всего каталога

    QFile currentFile;                                         ///< текущий отрытый файл
    QString currentRelPath;                                    ///< относительный путь
    QString currentFinalPath;                                  ///< полный итоговый путь на диске
    QString currentPartPath;                                   ///< полный путь к временному файлу
    QCryptographicHash fileHasher{QCryptographicHash::Sha256}; ///< состояние текущего крупного файла внутри каталога

    /// @brief Метод закрытия временного файла при обрыве или переключении на другой файл
    void abortCurrentFile() {
        if (currentFile.isOpen()) {
            currentFile.close();
            QFile::remove(currentPartPath);
        }
    }
};

} // namespace

class Server::ClientSession {
  public:
    ClientSession(Server &server, qintptr socketDescriptor) : m_server(server), m_socketDescriptor(socketDescriptor) {}

    /// @brief Метод запуска цикла обработки TCP-сессии одного клиента
    /// @details Насраивает сокет, принимает пакеты протокола в цикле и гаратированно вызывает cleanup() при завершении
    void run() {
        if (!m_socket.setSocketDescriptor(m_socketDescriptor)) {
            return;
        }
        tuneServerSocket(m_socket);

        m_clientIp = m_socket.peerAddress().toString();
        if (m_clientIp.startsWith(QStringLiteral("::ffff:"))) {
            m_clientIp = m_clientIp.mid(7);
        }

        emit m_server.clientConnected(m_clientIp);
        WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("NETWORK"), QStringLiteral("INFO"), m_clientIp,
                                                    QStringLiteral("Входящее TCP-подключение клиента"));

        while (m_server.m_isRunning.load() && m_socket.state() == QAbstractSocket::ConnectedState) {
            PacketHeader header{};
            if (!receiveExact(m_socket, &header, sizeof(header), m_server.m_isRunning)) {
                break;
            }
            if (header.magic != PROTOCOL_MAGIC || header.payloadSize > MAX_PACKET_PAYLOAD) {
                break;
            }

            // Быстрый путь для FileDataChunk: читаем напрямую в переиспользуемый блок AsyncFileWriter (0 аллокаций)
            if (header.type == PacketType::FileDataChunk) {
                if (!handleFileDataChunk(header)) {
                    break;
                }
                continue;
            }

            m_controlPayload.resize(static_cast<size_t>(header.payloadSize));
            if (header.payloadSize > 0 &&
                !receiveExact(m_socket, m_controlPayload.data(), m_controlPayload.size(), m_server.m_isRunning)) {
                break;
            }

            if (!dispatchPacket(header, m_controlPayload)) {
                break;
            }
        }

        cleanup();
    }

  private:
    Server &m_server;
    qintptr m_socketDescriptor = 0;
    QTcpSocket m_socket;
    QString m_clientIp;

    FileTransferState m_file;
    FolderTransferState m_folder;
    uint64_t m_currentTransferId = 0;
    bool m_transferSessionOpen = false;
    QElapsedTimer m_uiProgressTimer;
    std::vector<uint8_t> m_controlPayload;

    /// @brief Удаляет путь текущего .wdpart из списка активных передач сервера (m_activePartPaths)
    void releaseActivePart() {
        if (!m_file.partPath.isEmpty()) {
            std::lock_guard<std::mutex> lock(m_server.m_pathMutex);
            m_server.m_activePartPaths.erase(m_file.partPath);
        }
    }

    /// @brief Отправляет сигналы прогресса приема каталога не чаще раза в 80 мс
    void emitFolderProgressIfNeeded() {
        if (m_uiProgressTimer.elapsed() < 80) {
            return;
        }
        const uint64_t denom = std::max<uint64_t>(1, m_folder.expectedBytes);
        const QString dirLabel =
            QStringLiteral("📁 %1 (%2/%3)").arg(m_folder.name).arg(m_folder.verifiedFiles).arg(m_folder.expectedFiles);
        emit m_server.fileTransferProgress(dirLabel, std::min(m_folder.receivedBytes, denom), denom);
        if (m_transferSessionOpen) {
            emit m_server.transferSessionProgress(m_currentTransferId, dirLabel,
                                                  std::min(m_folder.receivedBytes, denom), denom);
        }
        m_uiProgressTimer.restart();
    }

    /// @brief Маршрутизирует принятый управляющий пакет в соответствующий обработчик
    /// @param header Заголовок пакета
    /// @param payload Полезная нагрузка пакета
    /// @return false, если сессию нужно завершить
    bool dispatchPacket(const PacketHeader &header, const std::vector<uint8_t> &payload) {
        switch (header.type) {
        case PacketType::FileSendRequest:
            return handleFileSendRequest(payload);
        case PacketType::FileTransferEnd:
            handleFileTransferEnd();
            return true;
        case PacketType::FolderSendRequest:
            return handleFolderSendRequest(payload);
        case PacketType::FolderDirEntry:
            handleFolderDirEntry(payload);
            return true;
        case PacketType::FolderSmallBatch:
            handleFolderSmallBatch(payload);
            return true;
        case PacketType::FolderFileBegin:
            handleFolderFileBegin(payload);
            return true;
        case PacketType::FolderFileChunk:
            handleFolderFileChunk(payload);
            return true;
        case PacketType::FolderFileEnd:
            handleFolderFileEnd(payload);
            return true;
        case PacketType::FolderTransferEnd:
            handleFolderTransferEnd(payload);
            return true;
        case PacketType::TextMessage:
            handleTextMessage(header, payload);
            return true;
        case PacketType::Disconnect:
            return false;
        default:
            return true;
        }
    }

    /// @brief Принимает чанк файла (FileDataChunk) напрямую в буфер AsyncFileWriter
    /// @param header Заголовок пакета с размером полезной нагрузки
    /// @return false при обрыве соединения или закрытом файле
    bool handleFileDataChunk(const PacketHeader &header) {
        if (!m_file.targetFile.isOpen()) {
            return false;
        }
        if (header.payloadSize == 0) {
            return true;
        }
        auto blk = m_file.asyncWriter.acquireBlock(static_cast<size_t>(header.payloadSize));
        if (!receiveExact(m_socket, blk.buf.data(), static_cast<size_t>(header.payloadSize), m_server.m_isRunning)) {
            m_file.asyncWriter.releaseUnused(std::move(blk));
            return false;
        }
        if (m_file.targetFile.isOpen() && header.payloadSize >= sizeof(ChunkHeader)) {
            ChunkHeader ch{};
            std::memcpy(&ch, blk.buf.data(), sizeof(ChunkHeader));
            const size_t avail = static_cast<size_t>(header.payloadSize) - sizeof(ChunkHeader);
            const size_t dataLen = std::min<size_t>(ch.chunkSize, avail);
            blk.offset = sizeof(ChunkHeader);
            blk.len = dataLen;
            m_file.asyncWriter.enqueueBlock(std::move(blk));

            m_file.receivedBytes += static_cast<uint64_t>(dataLen);
            if (m_uiProgressTimer.elapsed() >= 80 || m_file.receivedBytes >= m_file.expectedBytes) {
                emit m_server.fileTransferProgress(m_file.fileName, m_file.receivedBytes, m_file.expectedBytes);
                if (m_transferSessionOpen) {
                    emit m_server.transferSessionProgress(m_currentTransferId, m_file.fileName, m_file.receivedBytes,
                                                          m_file.expectedBytes);
                }
                m_uiProgressTimer.restart();
            }
        } else {
            m_file.asyncWriter.releaseUnused(std::move(blk));
        }
        return true;
    }

    /// @brief Обрабатывает запрос на прием файла (FileSendRequest), подтверждение и докачку (.wdpart)
    /// @param payload Сериализованная структура FileInfoPayload
    /// @return false, если пользователь отклонил приём
    bool handleFileSendRequest(const std::vector<uint8_t> &payload) {
        if (payload.size() < sizeof(FileInfoPayload) - 24) {
            return true;
        }
        FileInfoPayload info{};
        std::memcpy(&info, payload.data(), std::min(payload.size(), sizeof(info)));

        m_file.fileName = QFileInfo(QString::fromUtf8(info.fileName)).fileName();
        if (m_file.fileName.isEmpty()) {
            m_file.fileName = QStringLiteral("received_file");
        }
        m_file.expectedBytes = info.fileSize;
        m_file.receivedBytes = 0;
        m_file.senderName = QString::fromUtf8(info.senderName);
        m_file.senderDeviceId = QString::fromUtf8(info.senderDeviceId);

        bool accepted = true;
        if (!m_server.m_quickSave && m_server.m_confirmCallback) {
            accepted = m_server.m_confirmCallback(m_file.fileName, m_file.expectedBytes, m_file.senderName, m_clientIp,
                                                  m_file.senderDeviceId);
        }

        uint64_t resumeOffset = 0;
        uint64_t assignedTransferId = 0;
        if (accepted) {
            releaseActivePart();
            assignedTransferId = m_server.m_nextTransferId.fetch_add(1);
            const QString senderTag =
                sanitizeSenderTag(m_file.senderDeviceId.isEmpty() ? m_clientIp : m_file.senderDeviceId);

#ifdef Q_OS_ANDROID
            const QString pubDir = resolveAndroidPublicWinDropDir(&m_server);
            if (!pubDir.isEmpty()) {
                std::lock_guard<std::mutex> lock(m_server.m_pathMutex);
                m_server.m_downloadFolder = pubDir;
            }
#endif

            std::lock_guard<std::mutex> lock(m_server.m_pathMutex);
            QDir().mkpath(m_server.m_downloadFolder);
            m_file.targetPath = QDir(m_server.m_downloadFolder).filePath(m_file.fileName);

            const QString scopedPart = QDir(m_server.m_downloadFolder)
                                           .filePath(QStringLiteral("%1.%2.wdpart").arg(m_file.fileName, senderTag));

            if (m_server.m_activePartPaths.count(scopedPart) == 0) {
                m_file.partPath = scopedPart;
            } else {
                m_file.partPath =
                    QDir(m_server.m_downloadFolder)
                        .filePath(
                            QStringLiteral("%1.%2.%3.wdpart").arg(m_file.fileName, senderTag).arg(assignedTransferId));
            }
            m_server.m_activePartPaths.insert(m_file.partPath);

            QFileInfo partFi(m_file.partPath);
            if (partFi.exists() && partFi.isFile()) {
                const uint64_t partSz = static_cast<uint64_t>(std::max<qint64>(0, partFi.size()));
                if (partSz > 0 && partSz < m_file.expectedBytes) {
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
        sendAll(m_socket, respBytes.data(), respBytes.size());

        if (!accepted) {
            WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("TRANSFER"), QStringLiteral("WARN"), m_clientIp,
                                                        QStringLiteral("Отклонён входящий файл «%1» от %2 (%3 байт)")
                                                            .arg(m_file.fileName, m_file.senderName)
                                                            .arg(m_file.expectedBytes));
            return false;
        }

        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("TRANSFER"), QStringLiteral("INFO"), m_clientIp,
            resumeOffset > 0
                ? QStringLiteral("Докачка файла «%1» от %2 с %3 / %4 байт")
                      .arg(m_file.fileName, m_file.senderName)
                      .arg(resumeOffset)
                      .arg(m_file.expectedBytes)
                : QStringLiteral("Приём файла «%1» от %2 (%3 байт, %4)")
                      .arg(m_file.fileName, m_file.senderName)
                      .arg(m_file.expectedBytes)
                      .arg(m_server.m_quickSave ? QStringLiteral("Quick Save") : QStringLiteral("подтверждён")));

        m_currentTransferId = assignedTransferId;
        m_transferSessionOpen = true;
        emit m_server.fileTransferStarted(m_file.fileName, m_file.expectedBytes, m_file.senderName);
        emit m_server.transferSessionStarted(m_currentTransferId, m_file.fileName, m_file.expectedBytes,
                                             m_file.senderName);

        m_file.asyncWriter.stopAndJoin();
        if (m_file.targetFile.isOpen()) {
            m_file.targetFile.close();
        }
        m_file.targetFile.setFileName(m_file.partPath);

        bool opened = false;
        if (resumeOffset > 0) {
            opened = m_file.targetFile.open(QIODevice::ReadWrite) &&
                     m_file.targetFile.seek(static_cast<qint64>(resumeOffset));
            if (!opened) {
                if (m_file.targetFile.isOpen()) {
                    m_file.targetFile.close();
                }
                resumeOffset = 0;
            }
        }
        if (!opened) {
            opened = m_file.targetFile.open(QIODevice::WriteOnly | QIODevice::Truncate);
        }
        if (!opened) {
            releaseActivePart();
            const QString fallbackDir =
                QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/Downloads");
            std::lock_guard<std::mutex> lock(m_server.m_pathMutex);
            QDir().mkpath(fallbackDir);
            m_file.targetPath = QDir(fallbackDir).filePath(m_file.fileName);
            m_file.partPath =
                QDir(fallbackDir)
                    .filePath(QStringLiteral("%1.%2.wdpart").arg(m_file.fileName).arg(m_currentTransferId));
            m_server.m_activePartPaths.insert(m_file.partPath);
            m_file.targetFile.setFileName(m_file.partPath);
            (void)m_file.targetFile.open(QIODevice::WriteOnly | QIODevice::Truncate);
            resumeOffset = 0;
        }

        m_file.receivedBytes = resumeOffset;
        if (resumeOffset > 0) {
            emit m_server.fileTransferProgress(m_file.fileName, m_file.receivedBytes, m_file.expectedBytes);
            emit m_server.transferSessionProgress(m_currentTransferId, m_file.fileName, m_file.receivedBytes,
                                                  m_file.expectedBytes);
        }
        m_uiProgressTimer.start();
        m_file.asyncWriter.start(&m_file.targetFile);
        return true;
    }

    /// @brief Завершает прием файла (FileTransferEnd) останавливает запись, переименовывает .wdpart и уведомляет UI
    void handleFileTransferEnd() {
        m_file.asyncWriter.stopAndJoin();
        if (!m_file.targetFile.isOpen()) {
            return;
        }
        m_file.targetFile.flush();
        m_file.targetFile.close();

        QString finalFileName = m_file.fileName;
        {
            std::lock_guard<std::mutex> lock(m_server.m_pathMutex);
            const QString uniqueTarget = pickUniqueFinalPath(m_file.targetPath);
            if (QFile::rename(m_file.partPath, uniqueTarget)) {
                m_file.targetPath = uniqueTarget;
                finalFileName = QFileInfo(uniqueTarget).fileName();
            } else {
                m_file.targetPath = m_file.partPath;
            }
            m_server.m_activePartPaths.erase(m_file.partPath);
        }
        m_file.partPath.clear();

        QString finalSavedPath = m_file.targetPath;
        QString auditLocation = m_file.targetPath;
        QString finishedBanner = QStringLiteral("✓ Файл «%1» получен!").arg(finalFileName);

#ifdef Q_OS_ANDROID
        if (isPublicExternalPath(m_file.targetPath)) {
            // Файл уже записан напрямую в /storage/emulated/0/Download/WinDrop — просто индексируем для Галереи и Проводника
            scanAndroidMediaPath(&m_server, m_file.targetPath, false);
            finalSavedPath = m_file.targetPath;
            auditLocation = QStringLiteral("Download/WinDrop/%1").arg(finalFileName);
            finishedBanner = QStringLiteral("✓ «%1» → Download/WinDrop").arg(finalFileName);
        } else {
            const QString exportRes = exportFileToAndroidPublicStorage(&m_server, m_file.targetPath, finalFileName);
            if (exportRes.startsWith(QStringLiteral("OK|"))) {
                const int firstBar = 2;
                const int secondBar = exportRes.indexOf(QLatin1Char('|'), firstBar + 1);
                const QString publicPath = (secondBar > firstBar)
                                               ? exportRes.mid(firstBar + 1, secondBar - firstBar - 1)
                                               : QStringLiteral("Download/WinDrop/%1").arg(finalFileName);
                const QString contentUri = (secondBar > 0) ? exportRes.mid(secondBar + 1) : QString();

                const QString ext = QFileInfo(finalFileName).suffix().toLower();
                const bool isImg =
                    (ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg") || ext == QStringLiteral("png") ||
                     ext == QStringLiteral("webp") || ext == QStringLiteral("gif") || ext == QStringLiteral("bmp") ||
                     ext == QStringLiteral("heic") || ext == QStringLiteral("avif"));
                if (isImg) {
                    const QString previewDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
                                               QStringLiteral("/img_previews");
                    QDir().mkpath(previewDir);
                    const QString previewPath = QDir(previewDir)
                                                    .filePath(QStringLiteral("%1_%2_%3")
                                                                  .arg(QDateTime::currentMSecsSinceEpoch())
                                                                  .arg(m_currentTransferId)
                                                                  .arg(finalFileName));
                    if (QFile::rename(m_file.targetPath, previewPath)) {
                        finalSavedPath = previewPath;
                    } else {
                        QFile::remove(m_file.targetPath);
                        finalSavedPath = contentUri.isEmpty() ? m_file.targetPath : contentUri;
                    }
                } else {
                    QFile::remove(m_file.targetPath);
                    if (!contentUri.isEmpty()) {
                        finalSavedPath = contentUri;
                    }
                }
                auditLocation = publicPath;
                const QString folderHint = QFileInfo(publicPath).path();
                finishedBanner = QStringLiteral("✓ «%1» → %2").arg(finalFileName, folderHint);
            } else {
                const QString errDetail = exportRes.startsWith(QStringLiteral("ERR|"))
                                              ? exportRes.mid(4)
                                              : (exportRes.isEmpty() ? QStringLiteral("пустой ответ") : exportRes);
                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("TRANSFER"), QStringLiteral("ERROR"), m_clientIp,
                    QStringLiteral("Не удалось экспортировать «%1» в публичное хранилище: %2")
                        .arg(finalFileName, errDetail));
                finishedBanner = QStringLiteral("⚠ «%1» (кэш: %2)").arg(finalFileName, errDetail);
            }
        }
#endif

        WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("TRANSFER"), QStringLiteral("SUCCESS"), m_clientIp,
                                                    QStringLiteral("Файл «%1» успешно принят (%2 байт) → %3")
                                                        .arg(finalFileName)
                                                        .arg(m_file.expectedBytes)
                                                        .arg(auditLocation));
        if (m_transferSessionOpen) {
            emit m_server.transferSessionFinished(m_currentTransferId, finishedBanner, true);
            m_transferSessionOpen = false;
        }
        emit m_server.fileTransferCompleted(finalFileName, finalSavedPath, m_file.expectedBytes);
        emit m_server.fileTransferCompletedFrom(finalFileName, finalSavedPath, m_file.expectedBytes, m_file.senderName,
                                                m_clientIp, m_file.senderDeviceId);
    }

    /// @brief Обрабатывает запрос на прием каталога (FolderSendRequest), создает корневю папку и отправляет ответ
    /// @param payload Сериализованная структура FolderInfoPayload
    /// @return false, если пользователь отклонил приём
    bool handleFolderSendRequest(const std::vector<uint8_t> &payload) {
        if (payload.size() < sizeof(FolderInfoPayload)) {
            return true;
        }
        FolderInfoPayload info{};
        std::memcpy(&info, payload.data(), sizeof(info));

        m_folder.name = QFileInfo(QString::fromUtf8(info.folderName)).fileName();
        if (m_folder.name.isEmpty() || m_folder.name == QStringLiteral(".") || m_folder.name == QStringLiteral("..")) {
            m_folder.name = QStringLiteral("WinDrop_Folder");
        }
        m_folder.expectedBytes = info.totalBytes;
        m_folder.receivedBytes = 0;
        m_folder.expectedFiles = info.fileCount;
        m_folder.verifiedFiles = 0;
        m_folder.corruptedFiles = 0;
        m_folder.senderName = QString::fromUtf8(info.senderName);
        m_folder.senderDeviceId = QString::fromUtf8(info.senderDeviceId);
        m_folder.rootHasher.reset();

        const QString confirmLabel = QStringLiteral("📁 %1 (%2 файлов)").arg(m_folder.name).arg(info.fileCount);
        bool accepted = true;
        if (!m_server.m_quickSave && m_server.m_confirmCallback) {
            accepted = m_server.m_confirmCallback(confirmLabel, m_folder.expectedBytes, m_folder.senderName, m_clientIp,
                                                  m_folder.senderDeviceId);
        }

        Packet resp(PacketType::FolderSendResponse);
        resp.header.reserved = accepted ? 1 : 0;
        auto respBytes = resp.serialize();
        sendAll(m_socket, respBytes.data(), respBytes.size());

        if (!accepted) {
            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("WARN"), m_clientIp,
                QStringLiteral("Отклонён входящий каталог «%1» от %2 (%3 файлов, %4 байт)")
                    .arg(m_folder.name, m_folder.senderName)
                    .arg(info.fileCount)
                    .arg(m_folder.expectedBytes));
            return false;
        }

#ifdef Q_OS_ANDROID
        const QString pubFolderRoot = resolveAndroidPublicWinDropDir(&m_server);
        const QString baseFolderDir =
            !pubFolderRoot.isEmpty()
                ? pubFolderRoot
                : (QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/WinDrop_Folders"));
#else
        const QString baseFolderDir = m_server.m_downloadFolder;
#endif
        {
            std::lock_guard<std::mutex> lock(m_server.m_pathMutex);
            QDir().mkpath(baseFolderDir);
            m_folder.rootPath = pickUniqueFolderPath(baseFolderDir, m_folder.name);
            m_folder.name = QFileInfo(m_folder.rootPath).fileName();
            QDir().mkpath(toWinLongWritePath(m_folder.rootPath));
        }
        m_folder.active = true;

        WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("TRANSFER"), QStringLiteral("INFO"), m_clientIp,
                                                    QStringLiteral("Приём каталога «%1» от %2 (%3 файлов, %4 байт)")
                                                        .arg(m_folder.name, m_folder.senderName)
                                                        .arg(info.fileCount)
                                                        .arg(m_folder.expectedBytes));

        m_currentTransferId = m_server.m_nextTransferId.fetch_add(1);
        m_transferSessionOpen = true;
        const QString actualLabel = QStringLiteral("📁 %1 (%2 файлов)").arg(m_folder.name).arg(info.fileCount);
        emit m_server.fileTransferStarted(actualLabel, std::max<uint64_t>(1, m_folder.expectedBytes),
                                          m_folder.senderName);
        emit m_server.transferSessionStarted(m_currentTransferId, actualLabel,
                                             std::max<uint64_t>(1, m_folder.expectedBytes), m_folder.senderName);
        m_uiProgressTimer.start();
        return true;
    }

    /// @brief Создает подкаталог внутри принимаемой папки (FolderDirEntry) с проверкой безопасности пут
    /// @param payload Относительный путь подкаталога в UTF-8
    void handleFolderDirEntry(const std::vector<uint8_t> &payload) {
        if (!m_folder.active || payload.empty()) {
            return;
        }
        const QString rel = sanitizeRelativePath(
            QString::fromUtf8(reinterpret_cast<const char *>(payload.data()), static_cast<int>(payload.size())));
        if (!rel.isEmpty()) {
            const QString absDir = QDir(m_folder.rootPath).filePath(rel);
            QDir().mkpath(toWinLongWritePath(absDir));
        }
    }

    /// @brief Принимает пакет с пачкой мелких файлов (FolderSmallBatch), распаковывает и проверяет SHA-256 каждого
    /// @param payload Сжатый или сырой байт мелких файлов
    void handleFolderSmallBatch(const std::vector<uint8_t> &payload) {
        if (!m_folder.active || payload.empty()) {
            return;
        }
        const bool isCompressed = (payload[0] == 1);
        QByteArray rawBatch = isCompressed ? qUncompress(payload.data() + 1, static_cast<int>(payload.size() - 1))
                                           : QByteArray(reinterpret_cast<const char *>(payload.data() + 1),
                                                        static_cast<int>(payload.size() - 1));

        int pos = 0;
        uint32_t itemCount = 0;
        if (readLe<uint32_t>(rawBatch, pos, itemCount)) {
            for (uint32_t i = 0; i < itemCount; ++i) {
                uint16_t pathLen = 0;
                if (!readLe<uint16_t>(rawBatch, pos, pathLen) || pos + pathLen > rawBatch.size()) {
                    break;
                }
                const QByteArray relUtf8 = rawBatch.mid(pos, pathLen);
                pos += pathLen;

                uint32_t fileSize = 0;
                if (!readLe<uint32_t>(rawBatch, pos, fileSize) ||
                    pos + 32 + static_cast<int>(fileSize) > rawBatch.size()) {
                    break;
                }
                const QByteArray expectedHash = rawBatch.mid(pos, 32);
                pos += 32;
                const QByteArray fileData = rawBatch.mid(pos, static_cast<int>(fileSize));
                pos += static_cast<int>(fileSize);

                const QString safeRel = sanitizeRelativePath(QString::fromUtf8(relUtf8));
                if (safeRel.isEmpty()) {
                    ++m_folder.corruptedFiles;
                    continue;
                }

                const QByteArray actualHash = QCryptographicHash::hash(fileData, QCryptographicHash::Sha256);
                if (actualHash != expectedHash) {
                    ++m_folder.corruptedFiles;
                    WinDrop::Audit::AuditLogger::instance().log(
                        QStringLiteral("TRANSFER"), QStringLiteral("ERROR"), m_clientIp,
                        QStringLiteral("Ошибка SHA-256 файла «%1» в каталоге «%2»").arg(safeRel, m_folder.name));
                    continue;
                }

                const QString finalAbs = QDir(m_folder.rootPath).filePath(safeRel);
                const QString longFinal = toWinLongWritePath(finalAbs);
                const QString longPart = longFinal + QStringLiteral(".wdpart");
                QDir().mkpath(toWinLongWritePath(QFileInfo(finalAbs).absolutePath()));

                QFile outF(longPart);
                if (outF.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    const qint64 written = fileData.isEmpty() ? 0 : outF.write(fileData);
                    outF.close();
                    if (written == fileData.size() && (QFile::remove(longFinal), QFile::rename(longPart, longFinal))) {
                        ++m_folder.verifiedFiles;
                        m_folder.rootHasher.addData(relUtf8);
                        m_folder.rootHasher.addData(QByteArrayView("|", 1));
                        m_folder.rootHasher.addData(actualHash);
                    } else {
                        QFile::remove(longPart);
                        ++m_folder.corruptedFiles;
                    }
                } else {
                    ++m_folder.corruptedFiles;
                }

                m_folder.receivedBytes += fileSize;
            }
        }

        emitFolderProgressIfNeeded();
    }

    /// @brief Открывает временный wdpart для нового крупного файла внутри каталога (FolderFileBegin)
    /// @param payload Заголовок FolderFileBeginHeader и относительный путь файла
    void handleFolderFileBegin(const std::vector<uint8_t> &payload) {
        if (!m_folder.active || payload.size() < sizeof(FolderFileBeginHeader)) {
            return;
        }
        m_folder.abortCurrentFile();

        FolderFileBeginHeader bh{};
        std::memcpy(&bh, payload.data(), sizeof(bh));
        if (sizeof(bh) + bh.pathLen > payload.size()) {
            return;
        }
        const QByteArray relUtf8(reinterpret_cast<const char *>(payload.data() + sizeof(bh)), bh.pathLen);
        const QString safeRel = sanitizeRelativePath(QString::fromUtf8(relUtf8));
        if (safeRel.isEmpty()) {
            return;
        }
        m_folder.currentRelPath = QString::fromUtf8(relUtf8);
        const QString finalAbs = QDir(m_folder.rootPath).filePath(safeRel);
        m_folder.currentFinalPath = toWinLongWritePath(finalAbs);
        m_folder.currentPartPath = m_folder.currentFinalPath + QStringLiteral(".wdpart");
        QDir().mkpath(toWinLongWritePath(QFileInfo(finalAbs).absolutePath()));

        m_folder.currentFile.setFileName(m_folder.currentPartPath);
        (void)m_folder.currentFile.open(QIODevice::WriteOnly | QIODevice::Truncate);
        m_folder.fileHasher.reset();
    }

    /// @brief Принимает очередной чанк крупного файла каталога (FolderFileChunk), обновляет SHA-256 и пишет на диск
    /// @param payload Заголовок FolderChunkHeader и данные чанка (сжатые или сырые)
    void handleFolderFileChunk(const std::vector<uint8_t> &payload) {
        if (!m_folder.active || !m_folder.currentFile.isOpen() || payload.size() < sizeof(FolderChunkHeader)) {
            return;
        }
        FolderChunkHeader ch{};
        std::memcpy(&ch, payload.data(), sizeof(ch));
        const size_t avail = payload.size() - sizeof(ch);
        const size_t pLen = std::min<size_t>(ch.payloadSize, avail);
        const uint8_t *pPtr = payload.data() + sizeof(ch);

        if (ch.compressed == 1) {
            const QByteArray raw = qUncompress(pPtr, static_cast<int>(pLen));
            if (!raw.isEmpty()) {
                m_folder.fileHasher.addData(raw);
                m_folder.currentFile.write(raw);
                m_folder.receivedBytes += static_cast<uint64_t>(raw.size());
            }
        } else {
            m_folder.fileHasher.addData(
                QByteArrayView(reinterpret_cast<const char *>(pPtr), static_cast<qsizetype>(pLen)));
            m_folder.currentFile.write(reinterpret_cast<const char *>(pPtr), static_cast<qint64>(pLen));
            m_folder.receivedBytes += static_cast<uint64_t>(pLen);
        }

        emitFolderProgressIfNeeded();
    }

    /// @brief Завершает приём крупного файла (FolderFileEnd): сверяет SHA-256 и переименовывает .wdpart в итог
    /// @param payload Сериализованная структура FolderFileEndPayload
    void handleFolderFileEnd(const std::vector<uint8_t> &payload) {
        if (!m_folder.active || payload.size() < sizeof(FolderFileEndPayload)) {
            return;
        }
        FolderFileEndPayload ef{};
        std::memcpy(&ef, payload.data(), sizeof(ef));

        if (!m_folder.currentFile.isOpen()) {
            ++m_folder.corruptedFiles;
            return;
        }
        if (static_cast<uint64_t>(m_folder.currentFile.pos()) != ef.fileSize) {
            m_folder.currentFile.resize(static_cast<qint64>(ef.fileSize));
        }
        m_folder.currentFile.flush();
        m_folder.currentFile.close();

        const QByteArray actualHash = m_folder.fileHasher.result();
        const QByteArray expectedHash(reinterpret_cast<const char *>(ef.sha256), 32);
        if (actualHash == expectedHash) {
            QFile::remove(m_folder.currentFinalPath);
            if (QFile::rename(m_folder.currentPartPath, m_folder.currentFinalPath)) {
                ++m_folder.verifiedFiles;
                const QByteArray relUtf8 = m_folder.currentRelPath.toUtf8();
                m_folder.rootHasher.addData(relUtf8);
                m_folder.rootHasher.addData(QByteArrayView("|", 1));
                m_folder.rootHasher.addData(actualHash);
            } else {
                QFile::remove(m_folder.currentPartPath);
                ++m_folder.corruptedFiles;
            }
        } else {
            QFile::remove(m_folder.currentPartPath);
            ++m_folder.corruptedFiles;
            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("ERROR"), m_clientIp,
                QStringLiteral("Ошибка SHA-256 крупного файла «%1» в каталоге «%2»")
                    .arg(m_folder.currentRelPath, m_folder.name));
        }
    }

    /// @brief Завершает приём каталога (FolderTransferEnd): сверяет корневой SHA-256 и отправляет FolderVerifyResult
    /// @param payload Сериализованная структура FolderTransferEndPayload
    void handleFolderTransferEnd(const std::vector<uint8_t> &payload) {
        if (!m_folder.active || payload.size() < sizeof(FolderTransferEndPayload)) {
            return;
        }
        FolderTransferEndPayload endP{};
        std::memcpy(&endP, payload.data(), sizeof(endP));

        const QByteArray actualRootHash = m_folder.rootHasher.result();
        const QByteArray expectedRootHash(reinterpret_cast<const char *>(endP.rootSha256), 32);
        const bool rootMatch = (m_folder.corruptedFiles == 0 && actualRootHash == expectedRootHash);

        FolderVerifyResultPayload res{};
        res.verifiedFiles = m_folder.verifiedFiles;
        res.corruptedFiles = m_folder.corruptedFiles;
        res.rootHashMatch = rootMatch ? 1 : 0;

        Packet resPkt(PacketType::FolderVerifyResult);
        resPkt.setPayload({reinterpret_cast<const uint8_t *>(&res), sizeof(res)});
        const auto resBytes = resPkt.serialize();
        sendAll(m_socket, resBytes.data(), resBytes.size());

        QString folderAuditLocation = m_folder.rootPath;
        QString folderExportNote;
#ifdef Q_OS_ANDROID
        if (isPublicExternalPath(m_folder.rootPath)) {
            scanAndroidMediaPath(&m_server, m_folder.rootPath, true);
            folderAuditLocation = QStringLiteral("Download/WinDrop/%1").arg(m_folder.name);
            folderExportNote = QStringLiteral(" → Download/WinDrop/%1").arg(m_folder.name);
        } else {
            const QString folderExportRes =
                exportFolderToAndroidPublicStorage(&m_server, m_folder.rootPath, m_folder.name);
            if (folderExportRes.startsWith(QStringLiteral("OK|"))) {
                const QString countStr = folderExportRes.mid(3);
                folderAuditLocation = QStringLiteral("Download/WinDrop/%1 (%2 файлов)").arg(m_folder.name, countStr);
                folderExportNote = QStringLiteral(" → Download/WinDrop/%1").arg(m_folder.name);
            } else {
                const QString errDetail = folderExportRes.startsWith(QStringLiteral("ERR|"))
                                              ? folderExportRes.mid(4)
                                              : (folderExportRes.isEmpty() ? QStringLiteral("пустой ответ") : folderExportRes);
                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("TRANSFER"), QStringLiteral("ERROR"), m_clientIp,
                    QStringLiteral("Не удалось экспортировать каталог «%1» в Download/WinDrop: %2")
                        .arg(m_folder.name, errDetail));
                folderExportNote = QStringLiteral(" (кэш: %1)").arg(errDetail);
            }
        }
#endif

        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("TRANSFER"), rootMatch ? QStringLiteral("SUCCESS") : QStringLiteral("WARN"), m_clientIp,
            QStringLiteral("Каталог «%1» принят (%2 файлов, повреждено: %3, SHA-256: %4) → %5")
                .arg(m_folder.name)
                .arg(m_folder.verifiedFiles)
                .arg(m_folder.corruptedFiles)
                .arg(rootMatch ? QStringLiteral("OK") : QStringLiteral("MISMATCH"), folderAuditLocation));

        if (m_transferSessionOpen) {
            const QString integrityTag = (m_folder.corruptedFiles == 0 && rootMatch)
                                             ? QStringLiteral("SHA-256 ✓")
                                             : QStringLiteral("повреждено: %1").arg(m_folder.corruptedFiles);
            emit m_server.transferSessionFinished(m_currentTransferId,
                                                  QStringLiteral("✓ Каталог «%1» (%2 файлов • %3)%4")
                                                      .arg(m_folder.name)
                                                      .arg(m_folder.verifiedFiles)
                                                      .arg(integrityTag, folderExportNote),
                                                  true);
            m_transferSessionOpen = false;
        }

        emit m_server.folderTransferCompletedFrom(m_folder.name, m_folder.rootPath, m_folder.receivedBytes,
                                                  m_folder.verifiedFiles, m_folder.corruptedFiles, rootMatch,
                                                  m_folder.senderName, m_clientIp, m_folder.senderDeviceId);

        m_folder.active = false;
    }

    /// @brief Обрабатывает входящее текстовое сообщение (TextMessage), пишет в аудит и испускает сигналы
    /// @param header Заголовок пакета (используется targetMode: Direct/Group/Broadcast)
    /// @param payload Сериализованная структура TextMessagePayload
    void handleTextMessage(const PacketHeader &header, const std::vector<uint8_t> &payload) {
        if (payload.size() < sizeof(TextMessagePayload) - 24) {
            return;
        }
        TextMessagePayload msg{};
        std::memcpy(&msg, payload.data(), std::min(payload.size(), sizeof(msg)));
        const QString senderStr = QString::fromUtf8(msg.sender);
        const QString textStr = QString::fromUtf8(msg.text);
        const QString senderDevId = QString::fromUtf8(msg.senderDeviceId);
        const bool isBroadcast = (header.targetMode == TargetMode::Broadcast);
        const QString modeStr =
            isBroadcast ? QStringLiteral("Broadcast")
                        : (header.targetMode == TargetMode::Group ? QStringLiteral("Group") : QStringLiteral("Direct"));

        WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("MESSAGE"), QStringLiteral("SUCCESS"),
                                                    senderDevId.isEmpty() ? m_clientIp : senderDevId,
                                                    QStringLiteral("Входящее сообщение от %1 [%2, %3 байт]")
                                                        .arg(senderStr, modeStr)
                                                        .arg(textStr.toUtf8().size()));
        emit m_server.textMessageReceived(senderStr, textStr, isBroadcast);
        emit m_server.textMessageReceivedFrom(senderStr, m_clientIp, senderDevId, textStr, isBroadcast);
    }

    /// @brief Особождает ресурсы сессии при выходе или обрыве: останавливае потоки, закрывает файлы и сокеты
    void cleanup() {
        m_file.asyncWriter.stopAndJoin();
        m_folder.abortCurrentFile();
        if (m_file.targetFile.isOpen()) {
            m_file.targetFile.close();
        }
        releaseActivePart();
        if (m_transferSessionOpen) {
            emit m_server.transferSessionFinished(m_currentTransferId,
                                                  QStringLiteral("Передача прервана (сохранено для докачки)"), false);
            m_transferSessionOpen = false;
        }
        m_socket.disconnectFromHost();
        emit m_server.clientDisconnected(m_clientIp);
    }
};

void Server::handleClientDescriptor(qintptr socketDescriptor) {
    ClientSession session(*this, socketDescriptor);
    session.run();
}

} // namespace WinDrop::Net
