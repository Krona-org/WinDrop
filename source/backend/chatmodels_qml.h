#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QSet>
#include <QString>
#include <vector>

#include "chatmodels.h"
#include "localsendmodels.h"
#include "profilevault.h"

struct ChatEntry {
    QString id;
    QString title;
    QString subtitle;
    QString ip;
    int port = 8000;
    bool isBroadcast = false;
    bool isGroup = false;
    QStringList memberIds;
    bool isOnline = false;
    bool isFriend = false;
    bool isVerified = false;
    QString peerDeviceId;
    QByteArray publicKey;
    QString avatarLetter;
    QString lastMessage;
    QString lastTime;
    int unreadCount = 0;
};

class ChatListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int totalUnread READ totalUnread NOTIFY totalUnreadChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        SubtitleRole,
        IpRole,
        PortRole,
        IsBroadcastRole,
        IsGroupRole,
        MemberCountRole,
        IsOnlineRole,
        IsFriendRole,
        IsVerifiedRole,
        PeerDeviceIdRole,
        AvatarLetterRole,
        LastMessageRole,
        LastTimeRole,
        UnreadCountRole
    };

    explicit ChatListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int totalUnread() const;

    void setFilterText(const QString &filter);
    // Возвращает true, если у сохранённого друга обновился IP (например, по DHCP)
    bool syncDiscoveredDevices(const std::vector<DeviceItem> &devices);

    QString upsertFriend(const QString &name,
                         const QString &ip,
                         int port,
                         const QString &peerDeviceId = {},
                         const QByteArray &publicKey = {},
                         bool verified = false);
    QString createGroup(const QString &name, const QStringList &memberIds);
    bool promoteToFriend(const QString &chatId);
    bool setFriendVerified(const QString &chatId, bool verified);
    bool removeFriend(const QString &chatId);
    QString ensurePeerChat(const QString &senderName, const QString &ip, const QString &senderDeviceId = {}, int port = 8000);
    void updateLastMessage(const QString &chatId, const QString &preview, const QString &time, bool incrementUnread);
    void clearUnread(const QString &chatId);
    const ChatEntry *findById(const QString &chatId) const;
    bool isKnownFriend(const QString &ip, const QString &senderDeviceId = {}) const;

    void loadFromSavedFriends(const std::vector<WinDrop::Security::SavedFriend> &friends);
    std::vector<WinDrop::Security::SavedFriend> exportSavedChats(
        const QHash<QString, std::vector<MessageItem>> &history) const;
    void resetToDefault();

signals:
    void countChanged();
    void totalUnreadChanged();

private:
    static QString makeAvatarLetter(const QString &name);
    void initBroadcastEntry();
    void rebuildVisibleIndices();

    std::vector<ChatEntry> m_allChats;
    std::vector<size_t> m_visibleIndices;
    QString m_filterText;
};

class MessageListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        SenderNameRole,
        IsOutgoingRole,
        IsFileRole,
        ContentRole,
        ExtraInfoRole,
        FilePathRole,
        TimeRole,
        IsDeliveredRole
    };

    explicit MessageListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setMessages(const std::vector<MessageItem> &messages);
    void appendMessage(const MessageItem &message);
    void markDelivered(const QString &messageId);
    void removeMessages(const QSet<QString> &messageIds);
    void clear();

signals:
    void countChanged();

private:
    std::vector<MessageItem> m_messages;
};
