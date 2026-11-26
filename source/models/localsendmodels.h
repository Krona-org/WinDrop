#pragma once
#include <QByteArray>
#include <QString>
#include <vector>

enum class TargetMode {
    Broadcast, // Всем в локальной сети
    Group,     // Группе выбранных устройств
    Single     // Конкретному получателю
};

enum class PayloadType {
    File,
    Folder,
    Text,
    Clipboard,
    Media
};

struct PayloadItem {
    QString id;
    QString name;
    QString sizeStr;
    PayloadType type;
    QString preview;
};

struct DeviceItem {
    QString id;
    QString alias;      // e.g. "Быстрый Лимон (ПК)", "Ноутбук Денис"
    QString ip;         // e.g. "192.168.1.45"
    QString deviceType; // "Windows", "Android", "Linux", "Apple"
    QString icon;       // "💻", "📱", "🍎", "🐧", "📢"
    bool isOnline = true;
    bool isSelected = false;

    // Криптографическая идентификация P2P
    QString deviceId;             // "WD-7F3A-9C12"
    QByteArray publicKey;         // ECDSA P-256 public key blob
    bool signatureVerified = false;
};

struct AuditRecord {
    QString time;
    QString event;
    QString details;
    QString status; // "SUCCESS", "INFO", "WARN"
};

