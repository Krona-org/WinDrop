#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace WinDrop::Net {
constexpr uint16_t PROTOCOL_MAGIC = 0x5744;
constexpr uint16_t PROTOCOL_VERSION = 1;
constexpr int DEFAULT_PORT = 8000;
constexpr size_t CHUNK_SIZE = 64 * 1024;

enum class PacketType : uint16_t {
  Unknown = 0,

  AuthRequest,
  AuthResponce,
  UserList,

  TextMessage,

  FileSendRequest,
  FileSendResponse,
  FileDataChunk,
  FileTransferEnd,

  Ping,
  Pong,
  Diskonect
};

enum class TargetMode : uint8_t {
  Direct = 0,    // Конкретному пользователю
  Broadcast = 1, // Всем подключенным
  Group = 2      // Выбранной группе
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
#pragma pack(pop)

#pragma pack(push, 1)
// Полезная нагрузка для запроса на отправку файла (FileSendRequest)
struct FileInfoPayload {
  uint64_t fileSize = 0;           // Размер файла в байтах
  wchar_t fileName[256] = {0};     // Имя файла (например, "report.pdf")
  wchar_t senderName[64] = {0};    // Имя отправителя
  wchar_t recipientName[64] = {0}; // Имя получателя (для Direct-режима)
};
// Заголовок порции файла (FileDataChunk)
// а этим заголовком в payload сразу идут сырые байты файла (до 64 КБ)
struct ChunkHeader {
  uint64_t chunkIndex = 0; // Номер порции: 0, 1, 2...
  uint32_t chunkSize = 0;  // Реальный размер данных в этой порции
};
// Полезная нагрузка для текстового сообщения (TextMessage)
struct TextMessagePayload {
  wchar_t sender[64] = {0};
  wchar_t recipient[64] = {0};
  wchar_t text[1024] = {0};
};
#pragma pack(pop)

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

  // Хелпер: создать пакет запроса на отправку файла
  static Packet makeFileRequest(const std::wstring &fileName, uint64_t fileSize,
                                const std::wstring &sender,
                                const std::wstring &recipient,
                                TargetMode mode = TargetMode::Direct) {
    Packet p(PacketType::FileSendRequest, mode);
    FileInfoPayload info{};
    info.fileSize = fileSize;
    wcsncpy_s(info.fileName, fileName.c_str(), 255);
    wcsncpy_s(info.senderName, sender.c_str(), 63);
    wcsncpy_s(info.recipientName, recipient.c_str(), 63);
    p.setPayload({reinterpret_cast<const uint8_t *>(&info), sizeof(info)});
    return p;
  }
  // Хелпер: создать пакет с куском файла
  static Packet makeChunk(uint64_t chunkIndex, std::span<const uint8_t> bytes) {
    Packet p(PacketType::FileDataChunk);
    ChunkHeader ch{};
    ch.chunkIndex = chunkIndex;
    ch.chunkSize = static_cast<uint32_t>(bytes.size());
    p.payload.resize(sizeof(ChunkHeader) + bytes.size());
    memcpy(p.payload.data(), &ch, sizeof(ChunkHeader));
    if (!bytes.empty()) {
      memcpy(p.payload.data() + sizeof(ChunkHeader), bytes.data(),
             bytes.size());
    }
    p.header.payloadSize = p.payload.size();
    return p;
  }

  // Сериализация всего пакета (Заголовок + Тело) в байты для сокета
  [[nodiscard]] std::vector<uint8_t> serialize() const {
    std::vector<uint8_t> buffer(sizeof(PacketHeader) + payload.size());
    auto hdr = header;
    hdr.payloadSize = payload.size();

    memcpy(buffer.data(), &hdr, sizeof(PacketHeader));
    if (!payload.empty()) {
      memcpy(buffer.data() + sizeof(PacketHeader), payload.data(),
             payload.size());
    }
    return buffer;
  }
};

// Колбэки на лямбдах для асинхронных событий
using ProgressCallback =
    std::function<void(uint64_t transferred, uint64_t total)>;
using MessageCallback = std::function<void(
    const std::wstring &sender, const std::wstring &text, bool isBroadcast)>;

} // namespace WinDrop::Net