#pragma once
#include <QString>
#include <QDateTime>

enum class ChatType {
    Broadcast,  // Всем пользователям
    Group,      // Групповой чат
    Direct      // Личное сообщение (User -> User)
};

enum class MessageType {
    Text,
    Image,
    File,
    Audio
};

enum class UserStatus {
    Online,
    Away,
    Offline
};

struct UserItem {
    QString id;
    QString name;
    QString ipAddress;
    UserStatus status;
    QString avatarLetter;
};

struct ChatItem {
    QString id;
    QString title;
    ChatType type;
    QString lastMessage;
    QString lastTime;
    int unreadCount = 0;
    UserStatus status = UserStatus::Offline; // для direct чатов
    QString avatarLetter;
    QString subtitle; // например: "192.168.1.105" или "5 участников"
};

struct MessageItem {
    QString id;
    QString senderName;
    QString senderId;
    bool isOutgoing = false;
    MessageType type = MessageType::Text;
    QString content;   // текст сообщения или имя файла
    QString extraInfo; // размер файла (например: "4.8 МБ")
    QString filePath;  // путь к файлу на диске или Android content:// URI
    QString time;
    bool isDelivered = true;
};

