#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>
#include <vector>

#include "chatmodels.h"
#include "cryptoengine.h"

namespace WinDrop::Security {

struct ProfileSummary {
    QString id;          // Уникальный идентификатор файла профиля
    QString displayName; // Отображаемое имя ("Иван")
    QString deviceId;    // "WD-XXXX-XXXX" (может быть пустым для мигрированного профиля до первого входа)
};

struct SavedFriend {
    QString chatId;
    QString name;
    QString deviceId;      // "WD-XXXX-XXXX"
    QByteArray publicKey;  // Сырой Ed25519 public key (32 байта)
    QString lastIp;
    int lastPort = 8000;
    bool isFriend = true;
    bool isGroup = false;
    QStringList memberIds;
    bool verified = false;
    QString lastMessage;
    QString lastTime;
};

struct PendingDelivery {
    QString targetChatId;
    QString messageId;
    bool isFile = false;
    QString textOrFilePath;
    bool isGroupContext = false;
};

struct InvitePayload {
    QString name;
    QString deviceId;
    QByteArray publicKey;
    QString ip;
    int port = 8000;
};

class ProfileVault {
public:
    static QString profilesDir();
    static QString profileFilePath(const QString &profileId);
    static std::vector<ProfileSummary> listProfiles();
    static bool hasAnyProfile();

    // Создание нового профиля (с опцией "Запомнить меня")
    bool createProfile(const QString &displayName,
                       const QString &password,
                       bool rememberMe,
                       QString &outError);

    // Разблокировка выбранного профиля по паролю
    bool unlockProfile(const QString &profileId,
                       const QString &password,
                       bool rememberMe,
                       QString &outError);

    // Автовход по сохранённой сессии ("Запомнить меня")
    bool tryAutoLogin();

    // Импорт зашифрованного профиля (.wdv) с другого устройства (ПК / телефон)
    bool importVaultFromFile(const QString &sourcePathOrUri,
                             const QString &password,
                             bool rememberMe,
                             QString &outError);

    // Экспорт текущего зашифрованного профиля (.wdv) для переноса на другое устройство
    bool exportCurrentVault(const QString &targetFilePath, QString &outError) const;

    // Удаление локального профиля с устройства
    static bool deleteProfile(const QString &profileId);

    // Блокировка (если clearAutoLogin = true — сбрасывает "Запомнить меня")
    void lock(bool clearAutoLogin = true);
    bool save() const;

    static void clearRememberedSession();

    bool isUnlocked() const { return m_unlocked; }
    const QString &activeProfileId() const { return m_activeProfileId; }
    const QString &displayName() const { return m_displayName; }
    void setDisplayName(const QString &name);

    const IdentityKeyPair &identity() const { return m_identity; }

    const std::vector<SavedFriend> &friends() const { return m_friends; }
    void setFriends(const std::vector<SavedFriend> &friends);

    const QHash<QString, std::vector<MessageItem>> &chatHistory() const { return m_chatHistory; }
    void setChatHistory(const QHash<QString, std::vector<MessageItem>> &history);

    const std::vector<PendingDelivery> &pendingDeliveries() const { return m_pending; }
    void setPendingDeliveries(const std::vector<PendingDelivery> &pending);

    QString generateInviteCode(const QString &currentIp, int currentPort) const;
    static bool parseInviteCode(const QString &code, InvitePayload &outPayload, QString &outError);

private:
    static QString indexFilePath();
    static QString rememberedSessionPath();
    static QString legacyVaultPath();
    static void migrateLegacyVaultIfNeeded();
    static void upsertProfileIndex(const ProfileSummary &summary);
    static void removeFromProfileIndex(const QString &profileId);
    static QByteArray deviceBindingKey();

    bool parseDecryptedJson(const QByteArray &decrypted, QString &outError);
    void saveRememberedSession() const;

    bool m_unlocked = false;
    QString m_activeProfileId;
    QByteArray m_sessionSalt;
    QByteArray m_sessionEncKey;
    QByteArray m_sessionMacKey;

    QString m_displayName;
    IdentityKeyPair m_identity;
    std::vector<SavedFriend> m_friends;
    QHash<QString, std::vector<MessageItem>> m_chatHistory;
    std::vector<PendingDelivery> m_pending;
};

} // namespace WinDrop::Security
