#include "client.h"
#include "audit.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QTcpSocket>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <vector>

namespace WinDrop::Net {

namespace {

void tuneHighSpeedSocket(QTcpSocket &sock) {
    sock.setSocketOption(QAbstractSocket::LowDelayOption, 1);
#ifdef Q_OS_WIN
    sock.setSocketOption(QAbstractSocket::SendBufferSizeSocketOption, SOCKET_BUFFER_SIZE);
    sock.setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, SOCKET_BUFFER_SIZE);
#endif
    // На Android/Linux НЕ вызываем ручной SO_SNDBUF/SO_RCVBUF, чтобы не отключать
    // системный TCP Window Auto-Tuning ядра Linux!
    sock.setReadBufferSize(SOCKET_BUFFER_SIZE);
}

// Заливает данные в сокет с pipelining-окном: не останавливается на каждый пакет,
// пока в буфере сокета меньше PIPELINE_WINDOW_BYTES.
bool sendPipelinedSocket(QTcpSocket &sock, const void *data, size_t length) {
    const char *ptr = static_cast<const char *>(data);
    size_t total = 0;
    while (total < length) {
        const qint64 n = sock.write(ptr + total, static_cast<qint64>(length - total));
        if (n < 0) return false;
        total += static_cast<size_t>(n);

        if (sock.bytesToWrite() >= PIPELINE_WINDOW_BYTES) {
            if (!sock.waitForBytesWritten(15000)) return false;
        }
    }
    return true;
}

bool flushSocket(QTcpSocket &sock, int timeoutMs = 15000) {
    while (sock.bytesToWrite() > 0) {
        if (!sock.waitForBytesWritten(timeoutMs)) {
            return false;
        }
    }
    return true;
}

bool sendAllSocket(QTcpSocket &sock, const void *data, size_t length) {
    return sendPipelinedSocket(sock, data, length) && flushSocket(sock, 8000);
}

bool receiveExactSocket(QTcpSocket &sock, void *buffer, size_t length) {
    char *ptr = static_cast<char *>(buffer);
    size_t total = 0;
    while (total < length) {
        if (sock.bytesAvailable() == 0) {
            if (!sock.waitForReadyRead(30000)) return false;
        }
        const qint64 n = sock.read(ptr + total, static_cast<qint64>(length - total));
        if (n <= 0) return false;
        total += static_cast<size_t>(n);
    }
    return true;
}

struct FrameSlot {
    std::vector<uint8_t> data;
    size_t frameSize = 0;
    uint64_t payloadBytes = 0;
};

bool isAlreadyCompressedExt(const QString &fileName) {
    const QString ext = QFileInfo(fileName).suffix().toLower();
    static const QStringList kSkip = {
        QStringLiteral("zip"),  QStringLiteral("rar"),  QStringLiteral("7z"),
        QStringLiteral("gz"),   QStringLiteral("bz2"),  QStringLiteral("xz"),
        QStringLiteral("zst"),  QStringLiteral("lz4"),  QStringLiteral("png"),
        QStringLiteral("jpg"),  QStringLiteral("jpeg"), QStringLiteral("webp"),
        QStringLiteral("gif"),  QStringLiteral("avif"), QStringLiteral("mp4"),
        QStringLiteral("mkv"),  QStringLiteral("mov"),  QStringLiteral("avi"),
        QStringLiteral("webm"), QStringLiteral("mp3"),  QStringLiteral("aac"),
        QStringLiteral("ogg"),  QStringLiteral("opus"), QStringLiteral("flac"),
        QStringLiteral("apk"),  QStringLiteral("iso"),  QStringLiteral("pdf"),
        QStringLiteral("docx"), QStringLiteral("xlsx"), QStringLiteral("pptx"),
        QStringLiteral("wdv")
    };
    return kSkip.contains(ext);
}

QString toWinLongReadPath(const QString &path) {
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

template <typename T>
void appendLe(QByteArray &out, T v) {
    out.append(reinterpret_cast<const char *>(&v), sizeof(T));
}

bool sendPacketPipelined(QTcpSocket &sock, PacketType type, const void *payload, size_t payloadSize, TargetMode mode = TargetMode::Direct) {
    PacketHeader hdr{};
    hdr.magic = PROTOCOL_MAGIC;
    hdr.version = PROTOCOL_VERSION;
    hdr.targetMode = mode;
    hdr.type = type;
    hdr.payloadSize = static_cast<uint64_t>(payloadSize);
    if (!sendPipelinedSocket(sock, &hdr, sizeof(hdr))) return false;
    if (payloadSize > 0 && payload != nullptr) {
        if (!sendPipelinedSocket(sock, payload, payloadSize)) return false;
    }
    return true;
}

} // namespace

Client::Client(QObject *parent)
    : QObject(parent)
{
}

Client::~Client()
{
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
}

void Client::sendFileAsync(const QString &targetIp, int port,
                           const QString &filePath,
                           const QString &senderName,
                           const QString &recipientName,
                           TargetMode mode,
                           const QString &senderDeviceId)
{
    if (m_isSending.load()) {
        emit transferFailed(QStringLiteral("Уже выполняется отправка другого файла"));
        return;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_isSending.store(true);

    m_workerThread = std::thread([this, targetIp, port, filePath, senderName, recipientName, mode, senderDeviceId]() {
        QFile file(filePath);
        const QString fileName = QFileInfo(filePath).fileName();
        if (!file.open(QIODevice::ReadOnly)) {
            emit transferFailed(QStringLiteral("Не удалось открыть файл: %1").arg(fileName));
            m_isSending.store(false);
            return;
        }

        const uint64_t fileSize = static_cast<uint64_t>(file.size());
        emit transferStarted(fileName, fileSize);

        QTcpSocket socket;
        socket.connectToHost(targetIp, static_cast<quint16>(port));
        if (!socket.waitForConnected(5000)) {
            emit transferFailed(QStringLiteral("Не удалось подключиться к %1:%2").arg(targetIp).arg(port));
            m_isSending.store(false);
            return;
        }
        tuneHighSpeedSocket(socket);

        Packet req = Packet::makeFileRequest(
            fileName.toUtf8().toStdString(),
            fileSize,
            senderName.toUtf8().toStdString(),
            recipientName.toUtf8().toStdString(),
            mode,
            senderDeviceId.toUtf8().toStdString()
        );

        const auto reqBytes = req.serialize();
        if (!sendAllSocket(socket, reqBytes.data(), reqBytes.size())) {
            emit transferFailed(QStringLiteral("Не удалось отправить запрос передачи"));
            m_isSending.store(false);
            return;
        }

        PacketHeader respHdr{};
        if (!receiveExactSocket(socket, &respHdr, sizeof(respHdr)) ||
            respHdr.type != PacketType::FileSendResponse) {
            emit transferFailed(QStringLiteral("Получатель не ответил на запрос передачи"));
            m_isSending.store(false);
            return;
        }

        uint64_t resumeOffset = 0;
        if (respHdr.payloadSize >= sizeof(FileSendResponsePayload)) {
            FileSendResponsePayload respPayload{};
            if (!receiveExactSocket(socket, &respPayload, sizeof(respPayload))) {
                emit transferFailed(QStringLiteral("Ошибка чтения ответа передачи"));
                m_isSending.store(false);
                return;
            }
            if (respHdr.payloadSize > sizeof(respPayload)) {
                std::vector<uint8_t> skip(static_cast<size_t>(respHdr.payloadSize - sizeof(respPayload)));
                (void)receiveExactSocket(socket, skip.data(), skip.size());
            }
            resumeOffset = respPayload.resumeOffset;
        } else if (respHdr.payloadSize > 0) {
            std::vector<uint8_t> skip(static_cast<size_t>(respHdr.payloadSize));
            (void)receiveExactSocket(socket, skip.data(), skip.size());
        }

        if (respHdr.reserved == 0) {
            emit transferFailed(QStringLiteral("Получатель отклонил приём файла"));
            m_isSending.store(false);
            return;
        }

        if (resumeOffset > 0 && resumeOffset < fileSize && file.seek(static_cast<qint64>(resumeOffset))) {
            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("INFO"),
                targetIp,
                QStringLiteral("Докачка файла «%1» с позиции %2 / %3 байт")
                    .arg(fileName).arg(resumeOffset).arg(fileSize));
            emit transferProgress(resumeOffset, fileSize);
        } else {
            resumeOffset = 0;
        }

        // Конвейер с пулом переиспользуемых фрейм-буферов (0 аллокаций и 0 memcpy в цикле):
        // readerThread читает файл прямо в буфер фрейма, пока сетевой поток непрерывно шлёт предыдущий буфер.
        constexpr size_t kFrameHeaderBytes = sizeof(PacketHeader) + sizeof(ChunkHeader);
        constexpr size_t kPoolSize = 4;

        std::mutex qMutex;
        std::condition_variable qCv;
        std::deque<FrameSlot> freeSlots;
        std::deque<FrameSlot> readySlots;
        bool readerDone = false;
        bool abortPipe = false;

        for (size_t i = 0; i < kPoolSize; ++i) {
            FrameSlot slot;
            slot.data.resize(kFrameHeaderBytes + CHUNK_SIZE);
            freeSlots.push_back(std::move(slot));
        }

        std::thread readerThread([&]() {
            uint64_t remaining = fileSize - resumeOffset;
            uint64_t chunkIndex = resumeOffset / CHUNK_SIZE;

            while (remaining > 0) {
                FrameSlot slot;
                {
                    std::unique_lock<std::mutex> lock(qMutex);
                    qCv.wait(lock, [&]() { return !freeSlots.empty() || abortPipe; });
                    if (abortPipe) break;
                    slot = std::move(freeSlots.front());
                    freeSlots.pop_front();
                }

                const qint64 toRead = static_cast<qint64>(std::min<uint64_t>(CHUNK_SIZE, remaining));
                const qint64 bytesRead = file.read(
                    reinterpret_cast<char *>(slot.data.data() + kFrameHeaderBytes),
                    toRead);
                if (bytesRead <= 0) {
                    std::lock_guard<std::mutex> lock(qMutex);
                    freeSlots.push_back(std::move(slot));
                    break;
                }

                PacketHeader pktHdr{};
                pktHdr.magic = PROTOCOL_MAGIC;
                pktHdr.version = PROTOCOL_VERSION;
                pktHdr.targetMode = TargetMode::Direct;
                pktHdr.type = PacketType::FileDataChunk;
                pktHdr.payloadSize = sizeof(ChunkHeader) + static_cast<uint64_t>(bytesRead);

                ChunkHeader chunkHdr{};
                chunkHdr.chunkIndex = chunkIndex++;
                chunkHdr.chunkSize = static_cast<uint32_t>(bytesRead);

                std::memcpy(slot.data.data(), &pktHdr, sizeof(PacketHeader));
                std::memcpy(slot.data.data() + sizeof(PacketHeader), &chunkHdr, sizeof(ChunkHeader));
                slot.frameSize = kFrameHeaderBytes + static_cast<size_t>(bytesRead);
                slot.payloadBytes = static_cast<uint64_t>(bytesRead);

                remaining -= static_cast<uint64_t>(bytesRead);

                {
                    std::lock_guard<std::mutex> lock(qMutex);
                    readySlots.push_back(std::move(slot));
                }
                qCv.notify_all();
            }

            {
                std::lock_guard<std::mutex> lock(qMutex);
                readerDone = true;
            }
            qCv.notify_all();
        });

        uint64_t totalSent = resumeOffset;
        QElapsedTimer uiTimer;
        uiTimer.start();
        bool netOk = true;

        while (true) {
            FrameSlot slot;
            {
                std::unique_lock<std::mutex> lock(qMutex);
                qCv.wait(lock, [&]() { return !readySlots.empty() || readerDone; });
                if (readySlots.empty()) break;
                slot = std::move(readySlots.front());
                readySlots.pop_front();
            }

            if (!sendPipelinedSocket(socket, slot.data.data(), slot.frameSize)) {
                netOk = false;
                {
                    std::lock_guard<std::mutex> lock(qMutex);
                    abortPipe = true;
                    freeSlots.push_back(std::move(slot));
                }
                qCv.notify_all();
                break;
            }

            totalSent += slot.payloadBytes;

            {
                std::lock_guard<std::mutex> lock(qMutex);
                freeSlots.push_back(std::move(slot));
            }
            qCv.notify_all();

            // Троттлинг сигналов UI: не чаще 1 раза в 80 мс (экономит до 25% CPU на больших файлах)
            if (uiTimer.elapsed() >= 80 || totalSent == fileSize) {
                emit transferProgress(totalSent, fileSize);
                uiTimer.restart();
            }
        }

        if (readerThread.joinable()) {
            readerThread.join();
        }

        if (netOk && totalSent == fileSize && flushSocket(socket, 20000)) {
            Packet endPkt(PacketType::FileTransferEnd);
            const auto endBytes = endPkt.serialize();
            sendAllSocket(socket, endBytes.data(), endBytes.size());

            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("SUCCESS"),
                targetIp,
                QStringLiteral("Отправлен файл «%1» (%2 байт) → %3:%4")
                    .arg(fileName).arg(fileSize).arg(targetIp).arg(port));
            emit transferCompleted(fileName, fileSize);
        } else {
            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("ERROR"),
                targetIp,
                QStringLiteral("Обрыв отправки файла «%1» на %2:%3").arg(fileName, targetIp).arg(port));
            emit transferFailed(QStringLiteral("Передача была прервана из-за ошибки сети"));
        }

        socket.disconnectFromHost();
        if (socket.state() != QAbstractSocket::UnconnectedState) {
            socket.waitForDisconnected(1000);
        }
        m_isSending.store(false);
    });
}

void Client::sendFolderAsync(const QString &targetIp, int port,
                             const QString &folderPath,
                             const QString &senderName,
                             const QString &recipientName,
                             TargetMode mode,
                             const QString &senderDeviceId)
{
    if (m_isSending.load()) {
        emit transferFailed(QStringLiteral("Уже выполняется другая передача"));
        return;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_isSending.store(true);

    m_workerThread = std::thread([this, targetIp, port, folderPath, senderName, recipientName, mode, senderDeviceId]() {
        QFileInfo rootFi(folderPath);
        if (!rootFi.exists() || !rootFi.isDir()) {
            emit transferFailed(QStringLiteral("Каталог не найден: %1").arg(folderPath));
            m_isSending.store(false);
            return;
        }

        const QDir rootDir(rootFi.absoluteFilePath());
        QString folderName = rootDir.dirName();
        if (folderName.isEmpty()) folderName = QStringLiteral("WinDrop_Folder");

        std::vector<QString> relDirs;
        std::vector<FolderFileEntry> files;
        uint64_t totalBytes = 0;
        uint32_t skippedSymlinks = 0;

        QDirIterator it(rootDir.absolutePath(),
                        QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QFileInfo fi = it.fileInfo();
            if (fi.isSymLink()) {
                ++skippedSymlinks;
                continue;
            }
            QString rel = rootDir.relativeFilePath(fi.absoluteFilePath());
            rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
            if (rel.isEmpty() || rel == QStringLiteral(".")) continue;

            if (fi.isDir()) {
                relDirs.push_back(rel);
            } else if (fi.isFile()) {
                const uint64_t sz = static_cast<uint64_t>(std::max<qint64>(0, fi.size()));
                files.push_back({fi.absoluteFilePath(), rel, sz});
                totalBytes += sz;
            }
        }

        runFolderStream(targetIp, port, folderName, relDirs, files, totalBytes, skippedSymlinks,
                        senderName, recipientName, mode, senderDeviceId);
        m_isSending.store(false);
    });
}

void Client::sendFilesBundleAsync(const QString &targetIp, int port,
                                  const QString &bundleName,
                                  const QStringList &paths,
                                  const QString &senderName,
                                  const QString &recipientName,
                                  TargetMode mode,
                                  const QString &senderDeviceId)
{
    if (m_isSending.load()) {
        emit transferFailed(QStringLiteral("Уже выполняется другая передача"));
        return;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_isSending.store(true);

    m_workerThread = std::thread([this, targetIp, port, bundleName, paths, senderName, recipientName, mode, senderDeviceId]() {
        std::vector<QString> relDirs;
        std::vector<FolderFileEntry> files;
        QSet<QString> usedRelPaths;
        uint64_t totalBytes = 0;
        uint32_t skippedSymlinks = 0;

        auto makeUniqueRel = [&](const QString &candidate) -> QString {
            if (!usedRelPaths.contains(candidate.toLower())) {
                usedRelPaths.insert(candidate.toLower());
                return candidate;
            }
            QFileInfo cfi(candidate);
            const QString base = cfi.completeBaseName();
            const QString ext = cfi.suffix();
            const QString dir = cfi.path();
            for (int n = 2; n < 10000; ++n) {
                QString name = ext.isEmpty()
                    ? QStringLiteral("%1_%2").arg(base).arg(n)
                    : QStringLiteral("%1_%2.%3").arg(base).arg(n).arg(ext);
                QString full = (dir == QStringLiteral(".") || dir.isEmpty())
                    ? name
                    : (dir + QLatin1Char('/') + name);
                if (!usedRelPaths.contains(full.toLower())) {
                    usedRelPaths.insert(full.toLower());
                    return full;
                }
            }
            return candidate;
        };

        for (const QString &p : paths) {
            QFileInfo fi(p);
            if (!fi.exists() || fi.isSymLink()) continue;

            if (fi.isFile()) {
                const QString rel = makeUniqueRel(fi.fileName());
                const uint64_t sz = static_cast<uint64_t>(std::max<qint64>(0, fi.size()));
                files.push_back({fi.absoluteFilePath(), rel, sz});
                totalBytes += sz;
            } else if (fi.isDir()) {
                const QDir subRoot(fi.absoluteFilePath());
                QString prefix = subRoot.dirName();
                if (prefix.isEmpty()) prefix = QStringLiteral("Folder");
                relDirs.push_back(prefix);

                QDirIterator it(subRoot.absolutePath(),
                                QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                                QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    it.next();
                    const QFileInfo sfi = it.fileInfo();
                    if (sfi.isSymLink()) {
                        ++skippedSymlinks;
                        continue;
                    }
                    QString rel = subRoot.relativeFilePath(sfi.absoluteFilePath());
                    rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
                    if (rel.isEmpty() || rel == QStringLiteral(".")) continue;
                    const QString fullRel = prefix + QLatin1Char('/') + rel;
                    if (sfi.isDir()) {
                        relDirs.push_back(fullRel);
                    } else if (sfi.isFile()) {
                        const uint64_t sz = static_cast<uint64_t>(std::max<qint64>(0, sfi.size()));
                        files.push_back({sfi.absoluteFilePath(), makeUniqueRel(fullRel), sz});
                        totalBytes += sz;
                    }
                }
            }
        }

        if (files.empty() && relDirs.empty()) {
            emit transferFailed(QStringLiteral("Не найдено доступных файлов для отправки"));
            m_isSending.store(false);
            return;
        }

        QString cleanBundle = bundleName.trimmed();
        if (cleanBundle.isEmpty()) cleanBundle = QStringLiteral("WinDrop_Bundle");

        runFolderStream(targetIp, port, cleanBundle, relDirs, files, totalBytes, skippedSymlinks,
                        senderName, recipientName, mode, senderDeviceId);
        m_isSending.store(false);
    });
}

void Client::runFolderStream(const QString &targetIp,
                             int port,
                             const QString &folderName,
                             const std::vector<QString> &relDirs,
                             const std::vector<FolderFileEntry> &files,
                             uint64_t totalBytes,
                             uint32_t skippedSymlinks,
                             const QString &senderName,
                             const QString &recipientName,
                             TargetMode mode,
                             const QString &senderDeviceId)
{
        const uint64_t progressDenominator = std::max<uint64_t>(1, totalBytes);
        emit transferStarted(
            QStringLiteral("📁 %1 (%2 файлов)").arg(folderName).arg(files.size()),
            progressDenominator);

        QTcpSocket socket;
        socket.connectToHost(targetIp, static_cast<quint16>(port));
        if (!socket.waitForConnected(5000)) {
            emit transferFailed(QStringLiteral("Не удалось подключиться к %1:%2").arg(targetIp).arg(port));
            return;
        }
        tuneHighSpeedSocket(socket);

        FolderInfoPayload reqInfo{};
        reqInfo.totalBytes = totalBytes;
        reqInfo.fileCount = static_cast<uint32_t>(files.size());
        reqInfo.dirCount = static_cast<uint32_t>(relDirs.size());
        copyUtf8(reqInfo.folderName, sizeof(reqInfo.folderName), folderName.toUtf8().toStdString());
        copyUtf8(reqInfo.senderName, sizeof(reqInfo.senderName), senderName.toUtf8().toStdString());
        copyUtf8(reqInfo.recipientName, sizeof(reqInfo.recipientName), recipientName.toUtf8().toStdString());
        copyUtf8(reqInfo.senderDeviceId, sizeof(reqInfo.senderDeviceId), senderDeviceId.toUtf8().toStdString());

        Packet reqPkt(PacketType::FolderSendRequest, mode);
        reqPkt.setPayload({reinterpret_cast<const uint8_t *>(&reqInfo), sizeof(reqInfo)});
        const auto reqBytes = reqPkt.serialize();
        if (!sendAllSocket(socket, reqBytes.data(), reqBytes.size())) {
            emit transferFailed(QStringLiteral("Не удалось отправить запрос передачи каталога"));
            return;
        }

        PacketHeader respHdr{};
        if (!receiveExactSocket(socket, &respHdr, sizeof(respHdr)) ||
            respHdr.type != PacketType::FolderSendResponse) {
            emit transferFailed(QStringLiteral("Получатель не поддерживает или не ответил на передачу каталога"));
            return;
        }
        if (respHdr.reserved == 0) {
            emit transferFailed(QStringLiteral("Получатель отклонил приём каталога"));
            return;
        }

        bool netOk = true;
        // 1. Отправляем структуру каталогов (включая пустые папки)
        for (const QString &d : relDirs) {
            const QByteArray utf8 = d.toUtf8();
            if (!sendPacketPipelined(socket, PacketType::FolderDirEntry, utf8.constData(), static_cast<size_t>(utf8.size()))) {
                netOk = false;
                break;
            }
        }

        // 2. Потоковая передача файлов:
        //    - мелкие (<= 64 КБ) пакуются в сжатые батчи до 1 МБ (убирает тысячи задержек!)
        //    - крупные (> 64 КБ) идут 512 КБ чанками с адаптивным zlib-сжатием и SHA-256 trailer
        constexpr uint64_t kSmallFileLimit = 64 * 1024;
        constexpr uint32_t kMaxBatchFiles = 128;
        constexpr int kMaxBatchRawBytes = 1024 * 1024;

        QByteArray batchPayload;
        uint32_t batchCount = 0;
        batchPayload.reserve(kMaxBatchRawBytes + 8192);
        appendLe<uint32_t>(batchPayload, 0); // Заполнитель для itemCount

        auto flushSmallBatch = [&]() -> bool {
            if (batchCount == 0) return true;
            std::memcpy(batchPayload.data(), &batchCount, sizeof(uint32_t));

            QByteArray compressed = qCompress(batchPayload, 1);
            const bool useCompressed = !compressed.isEmpty() &&
                                       (compressed.size() * 10 < batchPayload.size() * 9);

            QByteArray wire;
            const QByteArray &src = useCompressed ? compressed : batchPayload;
            wire.reserve(1 + src.size());
            wire.append(static_cast<char>(useCompressed ? 1 : 0));
            wire.append(src);

            const bool ok = sendPacketPipelined(socket, PacketType::FolderSmallBatch,
                                                wire.constData(), static_cast<size_t>(wire.size()));
            batchPayload.clear();
            appendLe<uint32_t>(batchPayload, 0);
            batchCount = 0;
            return ok;
        };

        QCryptographicHash rootHasher(QCryptographicHash::Sha256);
        uint64_t totalSentBytes = 0;
        uint32_t sentFiles = 0;
        uint32_t skippedFiles = skippedSymlinks;
        QElapsedTimer uiTimer;
        uiTimer.start();
        QByteArray chunkReadBuf;
        chunkReadBuf.resize(static_cast<int>(CHUNK_SIZE));

        for (uint32_t idx = 0; idx < files.size() && netOk; ++idx) {
            const auto &fe = files[idx];
            QFile f(toWinLongReadPath(fe.absPath));
            if (!f.open(QIODevice::ReadOnly)) {
                ++skippedFiles;
                WinDrop::Audit::AuditLogger::instance().log(
                    QStringLiteral("TRANSFER"), QStringLiteral("WARN"),
                    targetIp,
                    QStringLiteral("Пропущен недоступный файл в каталоге: %1").arg(fe.relPath));
                continue;
            }

            const QByteArray relUtf8 = fe.relPath.toUtf8();
            if (relUtf8.size() > 65000) {
                ++skippedFiles;
                continue;
            }

            if (fe.size <= kSmallFileLimit) {
                const QByteArray content = f.readAll();
                const uint32_t actualSize = static_cast<uint32_t>(content.size());
                const QByteArray fileHash = QCryptographicHash::hash(content, QCryptographicHash::Sha256);

                if (batchCount > 0 &&
                    (batchCount >= kMaxBatchFiles || batchPayload.size() + 40 + relUtf8.size() + static_cast<int>(actualSize) > kMaxBatchRawBytes)) {
                    if (!flushSmallBatch()) {
                        netOk = false;
                        break;
                    }
                }

                appendLe<uint16_t>(batchPayload, static_cast<uint16_t>(relUtf8.size()));
                batchPayload.append(relUtf8);
                appendLe<uint32_t>(batchPayload, actualSize);
                batchPayload.append(fileHash);
                batchPayload.append(content);
                ++batchCount;

                rootHasher.addData(relUtf8);
                rootHasher.addData(QByteArrayView("|", 1));
                rootHasher.addData(fileHash);

                ++sentFiles;
                totalSentBytes += actualSize;

                if (batchCount >= kMaxBatchFiles || batchPayload.size() >= kMaxBatchRawBytes) {
                    if (!flushSmallBatch()) {
                        netOk = false;
                        break;
                    }
                }
            } else {
                // Перед крупным файлом сбрасываем накопленный батч мелких, чтобы порядок хеша совпадал 1-в-1
                if (!flushSmallBatch()) {
                    netOk = false;
                    break;
                }

                const bool allowCompress = !isAlreadyCompressedExt(fe.relPath);

                FolderFileBeginHeader beginHdr{};
                beginHdr.fileIndex = idx;
                beginHdr.fileSize = fe.size;
                beginHdr.pathLen = static_cast<uint16_t>(relUtf8.size());
                beginHdr.flags = allowCompress ? 1 : 0;

                QByteArray beginPayload;
                beginPayload.reserve(static_cast<int>(sizeof(beginHdr)) + relUtf8.size());
                beginPayload.append(reinterpret_cast<const char *>(&beginHdr), sizeof(beginHdr));
                beginPayload.append(relUtf8);

                if (!sendPacketPipelined(socket, PacketType::FolderFileBegin,
                                         beginPayload.constData(), static_cast<size_t>(beginPayload.size()))) {
                    netOk = false;
                    break;
                }

                QCryptographicHash fileHasher(QCryptographicHash::Sha256);
                uint64_t fileSent = 0;
                while (fileSent < fe.size && netOk) {
                    const qint64 toRead = static_cast<qint64>(std::min<uint64_t>(CHUNK_SIZE, fe.size - fileSent));
                    const qint64 bytesRead = f.read(chunkReadBuf.data(), toRead);
                    if (bytesRead <= 0) break;

                    fileHasher.addData(QByteArrayView(chunkReadBuf.constData(), bytesRead));

                    bool useComp = false;
                    QByteArray compBuf;
                    const char *sendPtr = chunkReadBuf.constData();
                    uint32_t sendLen = static_cast<uint32_t>(bytesRead);

                    if (allowCompress && bytesRead >= 2048) {
                        compBuf = qCompress(reinterpret_cast<const uchar *>(chunkReadBuf.constData()),
                                            static_cast<int>(bytesRead), 1);
                        if (!compBuf.isEmpty() && compBuf.size() * 10 < bytesRead * 9) {
                            useComp = true;
                            sendPtr = compBuf.constData();
                            sendLen = static_cast<uint32_t>(compBuf.size());
                        }
                    }

                    FolderChunkHeader ch{};
                    ch.fileIndex = idx;
                    ch.rawSize = static_cast<uint32_t>(bytesRead);
                    ch.payloadSize = sendLen;
                    ch.compressed = useComp ? 1 : 0;

                    PacketHeader pktHdr{};
                    pktHdr.magic = PROTOCOL_MAGIC;
                    pktHdr.version = PROTOCOL_VERSION;
                    pktHdr.targetMode = TargetMode::Direct;
                    pktHdr.type = PacketType::FolderFileChunk;
                    pktHdr.payloadSize = sizeof(FolderChunkHeader) + sendLen;

                    if (!sendPipelinedSocket(socket, &pktHdr, sizeof(pktHdr)) ||
                        !sendPipelinedSocket(socket, &ch, sizeof(ch)) ||
                        !sendPipelinedSocket(socket, sendPtr, sendLen)) {
                        netOk = false;
                        break;
                    }

                    fileSent += static_cast<uint64_t>(bytesRead);
                    totalSentBytes += static_cast<uint64_t>(bytesRead);

                    if (uiTimer.elapsed() >= 80) {
                        emit transferProgress(std::min(totalSentBytes, progressDenominator), progressDenominator);
                        uiTimer.restart();
                    }
                }

                if (!netOk) break;

                const QByteArray fileHash = fileHasher.result();
                FolderFileEndPayload endFile{};
                endFile.fileIndex = idx;
                endFile.fileSize = fileSent;
                if (fileHash.size() == 32) {
                    std::memcpy(endFile.sha256, fileHash.constData(), 32);
                }

                if (!sendPacketPipelined(socket, PacketType::FolderFileEnd, &endFile, sizeof(endFile))) {
                    netOk = false;
                    break;
                }

                rootHasher.addData(relUtf8);
                rootHasher.addData(QByteArrayView("|", 1));
                rootHasher.addData(fileHash);
                ++sentFiles;
            }

            if (uiTimer.elapsed() >= 80) {
                emit transferProgress(std::min(totalSentBytes, progressDenominator), progressDenominator);
                uiTimer.restart();
            }
        }

        if (netOk && !flushSmallBatch()) {
            netOk = false;
        }

        if (netOk) {
            emit transferProgress(progressDenominator, progressDenominator);
            const QByteArray rootHash = rootHasher.result();
            FolderTransferEndPayload endFolder{};
            endFolder.sentFiles = sentFiles;
            endFolder.skippedFiles = skippedFiles;
            endFolder.totalBytes = totalSentBytes;
            if (rootHash.size() == 32) {
                std::memcpy(endFolder.rootSha256, rootHash.constData(), 32);
            }

            if (sendPacketPipelined(socket, PacketType::FolderTransferEnd, &endFolder, sizeof(endFolder)) &&
                flushSocket(socket, 30000)) {
                PacketHeader verifyHdr{};
                FolderVerifyResultPayload verifyRes{};
                bool verifiedOk = false;
                if (receiveExactSocket(socket, &verifyHdr, sizeof(verifyHdr)) &&
                    verifyHdr.type == PacketType::FolderVerifyResult &&
                    verifyHdr.payloadSize == sizeof(verifyRes) &&
                    receiveExactSocket(socket, &verifyRes, sizeof(verifyRes))) {
                    verifiedOk = (verifyRes.corruptedFiles == 0 && verifyRes.rootHashMatch == 1);
                }

                if (verifiedOk) {
                    WinDrop::Audit::AuditLogger::instance().log(
                        QStringLiteral("TRANSFER"), QStringLiteral("SUCCESS"),
                        targetIp,
                        QStringLiteral("Отправлен каталог «%1» (%2 файлов, %3 байт, SHA-256 100% подтверждён) → %4:%5")
                            .arg(folderName).arg(verifyRes.verifiedFiles).arg(totalSentBytes).arg(targetIp).arg(port));
                    emit transferCompleted(
                        QStringLiteral("📁 %1 (%2 файлов • SHA-256 ✓)").arg(folderName).arg(verifyRes.verifiedFiles),
                        totalSentBytes);
                } else {
                    WinDrop::Audit::AuditLogger::instance().log(
                        QStringLiteral("TRANSFER"), QStringLiteral("WARN"),
                        targetIp,
                        QStringLiteral("Каталог «%1» передан с расхождениями (целых: %2, повреждённых: %3)")
                            .arg(folderName).arg(verifyRes.verifiedFiles).arg(verifyRes.corruptedFiles));
                    emit transferFailed(QStringLiteral("Каталог передан с ошибками целостности (повреждено файлов: %1)").arg(verifyRes.corruptedFiles));
                }
            } else {
                emit transferFailed(QStringLiteral("Ошибка завершения передачи каталога"));
            }
        } else {
            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("ERROR"),
                targetIp,
                QStringLiteral("Обрыв отправки каталога «%1» на %2:%3").arg(folderName, targetIp).arg(port));
            emit transferFailed(QStringLiteral("Передача каталога была прервана из-за ошибки сети"));
        }

        socket.disconnectFromHost();
        if (socket.state() != QAbstractSocket::UnconnectedState) {
            socket.waitForDisconnected(1000);
        }
}

void Client::sendMessageAsync(const QString &targetIp, int port,
                              const QString &sender, const QString &recipient,
                              const QString &text, TargetMode mode,
                              const QString &senderDeviceId)
{
    std::thread([targetIp, port, sender, recipient, text, mode, senderDeviceId]() {
        QTcpSocket socket;
        socket.connectToHost(targetIp, static_cast<quint16>(port));
        if (socket.waitForConnected(4000)) {
            socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
            Packet p(PacketType::TextMessage, mode);
            TextMessagePayload payload{};
            copyUtf8(payload.sender, sizeof(payload.sender), sender.toUtf8().toStdString());
            copyUtf8(payload.recipient, sizeof(payload.recipient), recipient.toUtf8().toStdString());
            copyUtf8(payload.text, sizeof(payload.text), text.toUtf8().toStdString());
            copyUtf8(payload.senderDeviceId, sizeof(payload.senderDeviceId), senderDeviceId.toUtf8().toStdString());

            p.setPayload({reinterpret_cast<const uint8_t *>(&payload), sizeof(payload)});
            const auto bytes = p.serialize();
            sendAllSocket(socket, bytes.data(), bytes.size());
            socket.disconnectFromHost();
        }
    }).detach();
}

} // namespace WinDrop::Net
