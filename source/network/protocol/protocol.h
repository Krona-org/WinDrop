#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace WinDrop::Net {

constexpr uint16_t PROTOCOL_MAGIC = 0x5744;                 // "Магические буквы" для обнаружения протокола
constexpr uint8_t PROTOCOL_VERSION = 3;                     // Кроссплатформенный UTF-8 протокол + senderDeviceId
constexpr int DEFAULT_PORT = 8000;                          // Порт по умолчанию
constexpr size_t CHUNK_SIZE = 512 * 1024;                   // 512 КБ чанк (высокая пропускная способность LAN/Wi-Fi)
constexpr int SOCKET_BUFFER_SIZE = 4 * 1024 * 1024;         // 4 МБ системный буфер TCP-сокета
constexpr uint64_t PIPELINE_WINDOW_BYTES = 2 * 1024 * 1024; // 2 МБ окно непрерывной подачи без пауз
constexpr uint64_t MAX_PACKET_PAYLOAD = 16 * 1024 * 1024;   // Защита от некорректных заголовков

enum class PacketType : uint16_t {
    Unknown = 0,

    AuthRequest,
    AuthResponse,
    UserList,

    TextMessage,

    FileSendRequest,
    FileSendResponse,
    FileDataChunk,
    FileTransferEnd,

    Ping,
    Pong,
    Disconnect,

    // Потоковая передача больших каталогов с контролем целостности SHA-256
    FolderSendRequest,
    FolderSendResponse,
    FolderDirEntry,
    FolderSmallBatch,
    FolderFileBegin,
    FolderFileChunk,
    FolderFileEnd,
    FolderTransferEnd,
    FolderVerifyResult
};

enum class TargetMode : uint8_t {
    Direct = 0,    // Конкретному пользователю
    Broadcast = 1, // Всем подключенным
    Group = 2      // Выбранной группе
};

enum class FileCategory : uint16_t {
    GenericFile = 0, //
    Archive = 1,
    Video = 2,
    Audio = 3,
    Image = 4,
    Document = 5
};

#pragma pack(push, 1)
struct PacketHeader {
    uint16_t magic = PROTOCOL_MAGIC;
    uint8_t version = PROTOCOL_VERSION;
    TargetMode targetMode = TargetMode::Direct;
    PacketType type = PacketType::Unknown;
    uint16_t reserved = 0;
    uint64_t payloadSize = 0;
};

struct FileInfoPayload {
    uint64_t fileSize = 0;
    char fileName[512] = {0};      // UTF-8
    char senderName[128] = {0};    // UTF-8
    char recipientName[128] = {0}; // UTF-8
    FileCategory category = FileCategory::GenericFile;
    char mimeType[64] = {0};       // UTF-8
    char senderDeviceId[24] = {0}; // "WD-XXXX-XXXX"
};

struct ChunkHeader {
    uint64_t chunkIndex = 0;
    uint32_t chunkSize = 0;
};

struct FileSendResponsePayload {
    uint64_t resumeOffset = 0; // 0 = передача с начала; >0 = докачка с указанного смещения (.wdpart)
};

struct TextMessagePayload {
    char sender[128] = {0};        // UTF-8
    char recipient[128] = {0};     // UTF-8
    char text[2048] = {0};         // UTF-8
    char senderDeviceId[24] = {0}; // "WD-XXXX-XXXX"
};

struct FolderInfoPayload {
    uint64_t totalBytes = 0;
    uint32_t fileCount = 0;
    uint32_t dirCount = 0;
    char folderName[512] = {0};    // UTF-8
    char senderName[128] = {0};    // UTF-8
    char recipientName[128] = {0}; // UTF-8
    char senderDeviceId[24] = {0}; // "WD-XXXX-XXXX"
};

struct FolderFileBeginHeader {
    uint32_t fileIndex = 0;
    uint64_t fileSize = 0;
    uint16_t pathLen = 0; // Далее идут pathLen байт UTF-8 относительного пути
    uint8_t flags = 0;    // Бит 0: разрешено zlib-сжатие чанков
    uint8_t reserved = 0;
};

struct FolderChunkHeader {
    uint32_t fileIndex = 0;
    uint32_t rawSize = 0;
    uint32_t payloadSize = 0;
    uint8_t compressed = 0; // 0 = сырые байты, 1 = qCompress (zlib)
    uint8_t reserved[3] = {0};
};

struct FolderFileEndPayload {
    uint32_t fileIndex = 0;
    uint64_t fileSize = 0;
    uint8_t sha256[32] = {0}; // Потоковый SHA-256 файла для строгой верификации
};

struct FolderTransferEndPayload {
    uint32_t sentFiles = 0;
    uint32_t skippedFiles = 0;
    uint64_t totalBytes = 0;
    uint8_t rootSha256[32] = {0}; // Итоговый SHA-256 манифеста всего каталога
};

struct FolderVerifyResultPayload {
    uint32_t verifiedFiles = 0;
    uint32_t corruptedFiles = 0;
    uint8_t rootHashMatch = 0; // 1 = весь каталог совпал бит-в-бит
    uint8_t reserved[3] = {0};
};
#pragma pack(pop)

inline void copyUtf8(char *dst, size_t dstSize, const std::string &src) {
    if (dstSize == 0)
        return;
    const size_t n = std::min(dstSize - 1, src.size());
    if (n > 0)
        std::memcpy(dst, src.data(), n);
    dst[n] = '\0';
}

/// @brief Представляет один пакет сетевого протокола WinDrop (заголовок + полезная нагрузка)
/// @details Содержит фабричные методы сборки пакетов (MakeFileRequest, makeChunk) и
/// метод serialize() для преобразования в плоский массив байтов перед отправкой по TCP
class Packet {
  public:
    PacketHeader header{};
    std::vector<uint8_t> payload;

    Packet() = default;
    Packet(PacketType type, TargetMode mode = TargetMode::Direct) {
        header.type = type;
        header.targetMode = mode;
    }

    void setPayload(std::span<const uint8_t> data) {
        payload.assign(data.begin(), data.end());
        header.payloadSize = payload.size();
    }

    static FileCategory detectCategory(const std::string &fileName) {
        auto dotPos = fileName.rfind('.');
        if (dotPos == std::string::npos)
            return FileCategory::GenericFile;
        std::string ext = fileName.substr(dotPos);
        for (char &c : ext)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        if (ext == ".zip" || ext == ".rar" || ext == ".7z" || ext == ".tar" || ext == ".gz" || ext == ".bz2" ||
            ext == ".xz" || ext == ".iso") {
            return FileCategory::Archive;
        }
        if (ext == ".mp4" || ext == ".mkv" || ext == ".avi" || ext == ".mov" || ext == ".wmv" || ext == ".flv" ||
            ext == ".webm" || ext == ".m4v") {
            return FileCategory::Video;
        }
        if (ext == ".mp3" || ext == ".wav" || ext == ".flac" || ext == ".aac" || ext == ".ogg" || ext == ".m4a" ||
            ext == ".wma" || ext == ".opus") {
            return FileCategory::Audio;
        }
        if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".gif" || ext == ".webp" || ext == ".bmp" ||
            ext == ".svg" || ext == ".ico") {
            return FileCategory::Image;
        }
        if (ext == ".pdf" || ext == ".doc" || ext == ".docx" || ext == ".txt" || ext == ".rtf" || ext == ".xls" ||
            ext == ".xlsx" || ext == ".csv" || ext == ".ppt" || ext == ".pptx") {
            return FileCategory::Document;
        }
        return FileCategory::GenericFile;
    }

    static Packet makeFileRequest(const std::string &fileNameUtf8, uint64_t fileSize, const std::string &senderUtf8,
                                  const std::string &recipientUtf8, TargetMode mode = TargetMode::Direct,
                                  const std::string &senderDeviceIdUtf8 = "",
                                  FileCategory cat = FileCategory::GenericFile, const std::string &mimeUtf8 = "") {
        Packet p(PacketType::FileSendRequest, mode);
        FileInfoPayload info{};
        info.fileSize = fileSize;
        copyUtf8(info.fileName, sizeof(info.fileName), fileNameUtf8);
        copyUtf8(info.senderName, sizeof(info.senderName), senderUtf8);
        copyUtf8(info.recipientName, sizeof(info.recipientName), recipientUtf8);
        copyUtf8(info.senderDeviceId, sizeof(info.senderDeviceId), senderDeviceIdUtf8);
        info.category = (cat != FileCategory::GenericFile) ? cat : detectCategory(fileNameUtf8);
        if (!mimeUtf8.empty()) {
            copyUtf8(info.mimeType, sizeof(info.mimeType), mimeUtf8);
        }
        p.setPayload({reinterpret_cast<const uint8_t *>(&info), sizeof(info)});
        return p;
    }

    /// @brief Создает пакет чанка файла
    /// @details Упаковывает ChunkHeader и сырые байты чанка в payload пакета
    /// @param chunkIndex Порядковый номер чанка
    /// @param bytes Срез байтов данных текущего чанка
    /// @return Готовый к сериализации объект Packet
    static Packet makeChunk(uint64_t chunkIndex, std::span<const uint8_t> bytes) {
        Packet p(PacketType::FileDataChunk);
        ChunkHeader ch{};
        ch.chunkIndex = chunkIndex;
        ch.chunkSize = static_cast<uint32_t>(bytes.size());
        p.payload.resize(sizeof(ChunkHeader) + bytes.size());
        std::memcpy(p.payload.data(), &ch, sizeof(ChunkHeader));
        if (!bytes.empty()) {
            std::memcpy(p.payload.data() + sizeof(ChunkHeader), bytes.data(), bytes.size());
        }
        p.header.payloadSize = p.payload.size();
        return p;
    }

    [[nodiscard]] std::vector<uint8_t> serialize() const {
        std::vector<uint8_t> buffer(sizeof(PacketHeader) + payload.size());
        auto hdr = header;
        hdr.payloadSize = payload.size();

        std::memcpy(buffer.data(), &hdr, sizeof(PacketHeader));
        if (!payload.empty()) {
            std::memcpy(buffer.data() + sizeof(PacketHeader), payload.data(), payload.size());
        }
        return buffer;
    }
};

} // namespace WinDrop::Net
