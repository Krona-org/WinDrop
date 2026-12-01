#include "chatmodels_qml.h"

#include <QDateTime>
#include <algorithm>

// ======================== ChatListModel ========================

ChatListModel::ChatListModel(QObject *parent)
    : QAbstractListModel(parent) {
    initBroadcastEntry();
    rebuildVisibleIndices();
}

void ChatListModel::initBroadcastEntry() {
    m_allChats.clear();
    ChatEntry broadcast;
    broadcast.id = QStringLiteral("broadcast");
    broadcast.title = QStringLiteral("Общий чат LAN");
    broadcast.subtitle = QStringLiteral("Все устройства в сети");
    broadcast.isBroadcast = true;
    broadcast.isOnline = true;
    broadcast.isFriend = false;
    broadcast.isVerified = false;
    broadcast.avatarLetter = QStringLiteral("LAN");
    broadcast.lastMessage = QStringLiteral("Сообщения всем участникам сети");
    m_allChats.push_back(broadcast);
}

int ChatListModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_visibleIndices.size());
}

QVariant ChatListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        index.row() >= static_cast<int>(m_visibleIndices.size())) {
        return {};
    }

    const auto &chat = m_allChats[m_visibleIndices[static_cast<size_t>(index.row())]];
    switch (role) {
    case IdRole:           return chat.id;
    case TitleRole:        return chat.title;
    case SubtitleRole:     return chat.subtitle;
    case IpRole:           return chat.ip;
    case PortRole:         return chat.port;
    case IsBroadcastRole:  return chat.isBroadcast;
    case IsGroupRole:      return chat.isGroup;
    case MemberCountRole:  return chat.memberIds.size();
    case IsOnlineRole:     return chat.isOnline;
    case IsFriendRole:     return chat.isFriend;
    case IsVerifiedRole:   return chat.isVerified;
    case PeerDeviceIdRole: return chat.peerDeviceId;
    case AvatarLetterRole: return chat.avatarLetter;
    case LastMessageRole:  return chat.lastMessage;
    case LastTimeRole:     return chat.lastTime;
    case UnreadCountRole:  return chat.unreadCount;
    default:               return {};
    }
}

QHash<int, QByteArray> ChatListModel::roleNames() const {
    return {
        {IdRole,           "chatId"},
        {TitleRole,        "title"},
        {SubtitleRole,     "subtitle"},
        {IpRole,           "ip"},
        {PortRole,         "port"},
        {IsBroadcastRole,  "isBroadcast"},
        {IsGroupRole,      "isGroup"},
        {MemberCountRole,  "memberCount"},
        {IsOnlineRole,     "isOnline"},
        {IsFriendRole,     "isFriend"},
        {IsVerifiedRole,   "isVerified"},
        {PeerDeviceIdRole, "peerDeviceId"},
        {AvatarLetterRole, "avatarLetter"},
        {LastMessageRole,  "lastMessage"},
        {LastTimeRole,     "lastTime"},
        {UnreadCountRole,  "unreadCount"}
    };
}

int ChatListModel::totalUnread() const {
    int sum = 0;
    for (const auto &c : m_allChats) {
        sum += c.unreadCount;
    }
    return sum;
}

void ChatListModel::setFilterText(const QString &filter) {
    const QString trimmed = filter.trimmed();
    if (trimmed == m_filterText) return;
    m_filterText = trimmed;
    rebuildVisibleIndices();
}

bool ChatListModel::syncDiscoveredDevices(const std::vector<DeviceItem> &devices) {
    bool friendAddressUpdated = false;

    for (auto &chat : m_allChats) {
        if (!chat.isBroadcast && !chat.isGroup) {
            chat.isOnline = false;
        }
    }

    for (const auto &dev : devices) {
        int port = 8000;
        if (dev.id.contains(':')) {
            bool ok = false;
            int p = dev.id.section(':', -1).toInt(&ok);
            if (ok && p > 0) port = p;
        }

        auto it = m_allChats.end();
        if (!dev.deviceId.isEmpty()) {
            it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
                return !c.isBroadcast && !c.isGroup &&
                       ((!c.peerDeviceId.isEmpty() && c.peerDeviceId == dev.deviceId) ||
                        (!c.publicKey.isEmpty() && !dev.publicKey.isEmpty() && c.publicKey == dev.publicKey));
            });
        }

        if (it == m_allChats.end()) {
            it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
                return !c.isBroadcast && !c.isGroup && c.ip == dev.ip &&
                       (dev.deviceId.isEmpty() || c.peerDeviceId.isEmpty());
            });
        }

        if (it != m_allChats.end()) {
            it->isOnline = true;
            if (it->isFriend && (it->ip != dev.ip || it->port != port ||
                                 (it->peerDeviceId.isEmpty() && !dev.deviceId.isEmpty()))) {
                friendAddressUpdated = true;
            }
            it->ip = dev.ip;
            it->port = port;
            if (it->peerDeviceId.isEmpty() && !dev.deviceId.isEmpty()) {
                it->peerDeviceId = dev.deviceId;
            }
            if (it->publicKey.isEmpty() && !dev.publicKey.isEmpty()) {
                it->publicKey = dev.publicKey;
            }
            if (!it->isFriend) {
                it->title = dev.alias;
                it->avatarLetter = makeAvatarLetter(dev.alias);
            }
            it->subtitle = !it->peerDeviceId.isEmpty()
                ? QStringLiteral("%1 • %2:%3").arg(it->peerDeviceId, dev.ip).arg(port)
                : QStringLiteral("%1:%2").arg(dev.ip).arg(port);
        } else {
            ChatEntry peer;
            peer.id = !dev.deviceId.isEmpty()
                ? QStringLiteral("id_%1").arg(dev.deviceId)
                : QStringLiteral("peer_%1").arg(dev.ip);
            peer.title = dev.alias;
            peer.ip = dev.ip;
            peer.port = port;
            peer.peerDeviceId = dev.deviceId;
            peer.publicKey = dev.publicKey;
            peer.subtitle = !dev.deviceId.isEmpty()
                ? QStringLiteral("%1 • %2:%3").arg(dev.deviceId, dev.ip).arg(port)
                : QStringLiteral("%1:%2").arg(dev.ip).arg(port);
            peer.isBroadcast = false;
            peer.isOnline = true;
            peer.isFriend = false;
            peer.isVerified = false;
            peer.avatarLetter = makeAvatarLetter(dev.alias);
            peer.lastMessage = dev.signatureVerified
                ? QStringLiteral("Подписанный узел в сети")
                : QStringLiteral("Обнаружен в локальной сети");
            m_allChats.push_back(peer);
        }
    }

    if (!m_allChats.empty() && m_allChats[0].isBroadcast) {
        m_allChats[0].subtitle = devices.empty()
            ? QStringLiteral("Локальная сеть • ожидание узлов")
            : QStringLiteral("Локальная сеть • %1 онлайн").arg(devices.size());
    }

    // Обновляем онлайн-статус и подписи для всех групп
    for (auto &chat : m_allChats) {
        if (!chat.isGroup) continue;
        int onlineCount = 0;
        for (const QString &mid : chat.memberIds) {
            const auto *member = findById(mid);
            if (member && member->isOnline) ++onlineCount;
        }
        chat.isOnline = (onlineCount > 0);
        chat.subtitle = QStringLiteral("Группа • %1 уч. (%2 онлайн)")
                            .arg(chat.memberIds.size())
                            .arg(onlineCount);
    }

    rebuildVisibleIndices();
    return friendAddressUpdated;
}

QString ChatListModel::upsertFriend(const QString &name,
                                    const QString &ip,
                                    int port,
                                    const QString &peerDeviceId,
                                    const QByteArray &publicKey,
                                    bool verified) {
    const QString cleanIp = ip.trimmed();
    const QString cleanDevId = peerDeviceId.trimmed();
    if (cleanIp.isEmpty() && cleanDevId.isEmpty()) return {};

    const QString displayName = name.trimmed().isEmpty()
        ? (!cleanDevId.isEmpty() ? cleanDevId : QStringLiteral("Друг %1").arg(cleanIp))
        : name.trimmed();

    auto it = m_allChats.end();
    if (!cleanDevId.isEmpty()) {
        it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
            return !c.isBroadcast && c.peerDeviceId == cleanDevId;
        });
    }
    if (it == m_allChats.end() && !cleanIp.isEmpty()) {
        it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
            return !c.isBroadcast && !c.isGroup && c.ip == cleanIp &&
                   (cleanDevId.isEmpty() || c.peerDeviceId.isEmpty());
        });
    }

    QString chatId;
    if (it != m_allChats.end()) {
        it->title = displayName;
        if (!cleanIp.isEmpty()) it->ip = cleanIp;
        it->port = port;
        if (!cleanDevId.isEmpty()) it->peerDeviceId = cleanDevId;
        if (!publicKey.isEmpty()) it->publicKey = publicKey;
        it->isFriend = true;
        if (verified) it->isVerified = true;
        it->subtitle = !it->peerDeviceId.isEmpty()
            ? QStringLiteral("%1 • %2:%3").arg(it->peerDeviceId, it->ip).arg(it->port)
            : QStringLiteral("%1:%2").arg(it->ip).arg(it->port);
        it->avatarLetter = makeAvatarLetter(displayName);
        chatId = it->id;
    } else {
        ChatEntry entry;
        entry.id = !cleanDevId.isEmpty()
            ? QStringLiteral("id_%1").arg(cleanDevId)
            : QStringLiteral("peer_%1").arg(cleanIp);
        entry.title = displayName;
        entry.ip = cleanIp;
        entry.port = port;
        entry.peerDeviceId = cleanDevId;
        entry.publicKey = publicKey;
        entry.subtitle = !cleanDevId.isEmpty()
            ? QStringLiteral("%1 • %2:%3").arg(cleanDevId, cleanIp).arg(port)
            : QStringLiteral("%1:%2").arg(cleanIp).arg(port);
        entry.isBroadcast = false;
        entry.isOnline = false;
        entry.isFriend = true;
        entry.isVerified = verified;
        entry.avatarLetter = makeAvatarLetter(displayName);
        entry.lastMessage = verified
            ? QStringLiteral("Ключ подтверждён")
            : QStringLiteral("Добавлен в друзья");
        chatId = entry.id;
        m_allChats.push_back(entry);
    }

    rebuildVisibleIndices();
    return chatId;
}

QString ChatListModel::createGroup(const QString &name, const QStringList &memberIds) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || memberIds.isEmpty()) return {};

    ChatEntry grp;
    grp.id = QStringLiteral("grp_%1").arg(QDateTime::currentMSecsSinceEpoch());
    grp.title = trimmed;
    grp.isGroup = true;
    grp.isFriend = true;
    grp.memberIds = memberIds;

    int onlineCount = 0;
    for (const QString &mid : memberIds) {
        if (const auto *m = findById(mid); m && m->isOnline) ++onlineCount;
    }
    grp.isOnline = (onlineCount > 0);
    grp.subtitle = QStringLiteral("Группа • %1 уч. (%2 онлайн)").arg(memberIds.size()).arg(onlineCount);
    grp.avatarLetter = makeAvatarLetter(trimmed);
    grp.lastMessage = QStringLiteral("Группа создана (%1 уч.)").arg(memberIds.size());
    m_allChats.push_back(grp);

    rebuildVisibleIndices();
    return grp.id;
}

bool ChatListModel::promoteToFriend(const QString &chatId) {
    auto it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
        return c.id == chatId;
    });
    if (it == m_allChats.end() || it->isBroadcast || it->isGroup) return false;
    it->isFriend = true;
    rebuildVisibleIndices();
    return true;
}

bool ChatListModel::setFriendVerified(const QString &chatId, bool verified) {
    auto it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
        return c.id == chatId;
    });
    if (it == m_allChats.end() || it->isBroadcast) return false;

    it->isFriend = true;
    it->isVerified = verified;
    rebuildVisibleIndices();
    return true;
}

bool ChatListModel::removeFriend(const QString &chatId) {
    if (chatId == QStringLiteral("broadcast")) return false;
    auto it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
        return c.id == chatId;
    });
    if (it == m_allChats.end()) return false;

    m_allChats.erase(it);
    rebuildVisibleIndices();
    emit totalUnreadChanged();
    return true;
}

QString ChatListModel::ensurePeerChat(const QString &senderName, const QString &ip,
                                      const QString &senderDeviceId, int port) {
    const QString cleanDevId = senderDeviceId.trimmed();
    auto it = m_allChats.end();

    if (!cleanDevId.isEmpty()) {
        it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
            return !c.isBroadcast && !c.isGroup && !c.peerDeviceId.isEmpty() && c.peerDeviceId == cleanDevId;
        });
    }
    if (it == m_allChats.end() && !ip.isEmpty()) {
        it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
            return !c.isBroadcast && !c.isGroup && c.ip == ip &&
                   (cleanDevId.isEmpty() || c.peerDeviceId.isEmpty());
        });
    }

    if (it != m_allChats.end()) {
        it->isOnline = true;
        if (!ip.isEmpty()) it->ip = ip;
        if (it->peerDeviceId.isEmpty() && !cleanDevId.isEmpty()) {
            it->peerDeviceId = cleanDevId;
            it->subtitle = QStringLiteral("%1 • %2:%3").arg(cleanDevId, it->ip).arg(it->port);
        }
        if (!it->isFriend && !senderName.isEmpty()) {
            it->title = senderName;
            it->avatarLetter = makeAvatarLetter(senderName);
        }
        return it->id;
    }

    ChatEntry entry;
    entry.id = !cleanDevId.isEmpty()
        ? QStringLiteral("id_%1").arg(cleanDevId)
        : QStringLiteral("peer_%1").arg(ip);
    entry.title = senderName.isEmpty() ? (!cleanDevId.isEmpty() ? cleanDevId : ip) : senderName;
    entry.peerDeviceId = cleanDevId;
    entry.subtitle = !cleanDevId.isEmpty()
        ? QStringLiteral("%1 • %2:%3").arg(cleanDevId, ip).arg(port)
        : QStringLiteral("%1:%2").arg(ip).arg(port);
    entry.ip = ip;
    entry.port = port;
    entry.isBroadcast = false;
    entry.isOnline = true;
    entry.isFriend = false;
    entry.avatarLetter = makeAvatarLetter(entry.title);
    m_allChats.push_back(entry);
    rebuildVisibleIndices();
    return entry.id;
}

void ChatListModel::updateLastMessage(const QString &chatId, const QString &preview,
                                      const QString &time, bool incrementUnread) {
    auto it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
        return c.id == chatId;
    });
    if (it == m_allChats.end()) return;

    it->lastMessage = preview;
    it->lastTime = time;
    if (incrementUnread) {
        it->unreadCount += 1;
        emit totalUnreadChanged();
    }

    rebuildVisibleIndices();
}

void ChatListModel::clearUnread(const QString &chatId) {
    auto it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
        return c.id == chatId;
    });
    if (it == m_allChats.end() || it->unreadCount == 0) return;

    it->unreadCount = 0;
    emit totalUnreadChanged();
    rebuildVisibleIndices();
}

const ChatEntry *ChatListModel::findById(const QString &chatId) const {
    auto it = std::find_if(m_allChats.begin(), m_allChats.end(), [&](const ChatEntry &c) {
        return c.id == chatId;
    });
    return (it != m_allChats.end()) ? &(*it) : nullptr;
}

bool ChatListModel::isKnownFriend(const QString &ip, const QString &senderDeviceId) const {
    const QString cleanDevId = senderDeviceId.trimmed();
    for (const auto &c : m_allChats) {
        if (c.isBroadcast || c.isGroup || !c.isFriend) continue;
        if (!cleanDevId.isEmpty()) {
            if (!c.peerDeviceId.isEmpty() && c.peerDeviceId == cleanDevId) return true;
            // Совместимость для друга, добавленного вручную только по IP до первого обмена ID
            if (c.peerDeviceId.isEmpty() && !ip.isEmpty() && c.ip == ip) return true;
        } else {
            // Совместимость со старым клиентом v2 (без senderDeviceId в пакете)
            if (!ip.isEmpty() && c.ip == ip) return true;
        }
    }
    return false;
}

void ChatListModel::loadFromSavedFriends(const std::vector<WinDrop::Security::SavedFriend> &friends) {
    initBroadcastEntry();

    for (const auto &f : friends) {
        if (f.chatId == QStringLiteral("broadcast")) {
            if (!f.lastMessage.isEmpty()) m_allChats[0].lastMessage = f.lastMessage;
            if (!f.lastTime.isEmpty()) m_allChats[0].lastTime = f.lastTime;
            continue;
        }

        ChatEntry entry;
        entry.id = !f.chatId.isEmpty()
            ? f.chatId
            : (!f.deviceId.isEmpty()
                   ? QStringLiteral("id_%1").arg(f.deviceId)
                   : QStringLiteral("peer_%1").arg(f.lastIp));
        entry.title = f.name.isEmpty() ? (!f.deviceId.isEmpty() ? f.deviceId : f.lastIp) : f.name;
        entry.ip = f.lastIp;
        entry.port = f.lastPort;
        entry.peerDeviceId = f.deviceId;
        entry.publicKey = f.publicKey;
        entry.subtitle = !f.deviceId.isEmpty()
            ? QStringLiteral("%1 • %2:%3").arg(f.deviceId, f.lastIp).arg(f.lastPort)
            : QStringLiteral("%1:%2").arg(f.lastIp).arg(f.lastPort);
        entry.isBroadcast = false;
        entry.isGroup = f.isGroup;
        entry.memberIds = f.memberIds;
        entry.isOnline = false;
        entry.isFriend = f.isFriend || f.isGroup;
        entry.isVerified = f.verified;
        entry.avatarLetter = makeAvatarLetter(entry.title);
        if (f.isGroup) {
            entry.subtitle = QStringLiteral("Группа • %1 уч. (0 онлайн)").arg(f.memberIds.size());
        }
        entry.lastMessage = !f.lastMessage.isEmpty()
            ? f.lastMessage
            : (f.isGroup
                   ? QStringLiteral("Группа (%1 уч.)").arg(f.memberIds.size())
                   : (f.verified ? QStringLiteral("Подтверждённый друг") : QStringLiteral("Друг • нажмите чтобы написать")));
        entry.lastTime = f.lastTime;
        m_allChats.push_back(entry);
    }

    rebuildVisibleIndices();
    emit totalUnreadChanged();
}

std::vector<WinDrop::Security::SavedFriend> ChatListModel::exportSavedChats(
    const QHash<QString, std::vector<MessageItem>> &history) const {
    std::vector<WinDrop::Security::SavedFriend> result;
    for (const auto &c : m_allChats) {
        const bool hasMsgs = history.contains(c.id) && !history.value(c.id).empty();
        if (!c.isFriend && !c.isGroup && !hasMsgs) continue;

        WinDrop::Security::SavedFriend f;
        f.chatId = c.id;
        f.name = c.title;
        f.deviceId = c.peerDeviceId;
        f.publicKey = c.publicKey;
        f.lastIp = c.ip;
        f.lastPort = c.port;
        f.isFriend = c.isFriend;
        f.isGroup = c.isGroup;
        f.memberIds = c.memberIds;
        f.verified = c.isVerified;
        f.lastMessage = c.lastMessage;
        f.lastTime = c.lastTime;
        result.push_back(f);
    }
    return result;
}

void ChatListModel::resetToDefault() {
    initBroadcastEntry();
    m_filterText.clear();
    rebuildVisibleIndices();
    emit totalUnreadChanged();
}

QString ChatListModel::makeAvatarLetter(const QString &name) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) return QStringLiteral("?");
    const QStringList parts = trimmed.split(' ', Qt::SkipEmptyParts);
    if (parts.size() >= 2) {
        return (parts[0].left(1) + parts[1].left(1)).toUpper();
    }
    return trimmed.left(2).toUpper();
}

void ChatListModel::rebuildVisibleIndices() {
    beginResetModel();
    m_visibleIndices.clear();
    const QString needle = m_filterText.toLower();

    for (size_t i = 0; i < m_allChats.size(); ++i) {
        const auto &c = m_allChats[i];
        if (needle.isEmpty() ||
            c.title.toLower().contains(needle) ||
            c.ip.toLower().contains(needle) ||
            c.peerDeviceId.toLower().contains(needle) ||
            c.subtitle.toLower().contains(needle)) {
            m_visibleIndices.push_back(i);
        }
    }
    endResetModel();
    emit countChanged();
}

// ======================== MessageListModel ========================

MessageListModel::MessageListModel(QObject *parent)
    : QAbstractListModel(parent) {}

int MessageListModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_messages.size());
}

QVariant MessageListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        index.row() >= static_cast<int>(m_messages.size())) {
        return {};
    }

    const auto &m = m_messages[static_cast<size_t>(index.row())];
    switch (role) {
    case IdRole:          return m.id;
    case SenderNameRole:  return m.senderName;
    case IsOutgoingRole:  return m.isOutgoing;
    case IsFileRole:      return (m.type == MessageType::File);
    case ContentRole:     return m.content;
    case ExtraInfoRole:   return m.extraInfo;
    case FilePathRole:    return m.filePath;
    case TimeRole:        return m.time;
    case IsDeliveredRole: return m.isDelivered;
    default:              return {};
    }
}

QHash<int, QByteArray> MessageListModel::roleNames() const {
    return {
        {IdRole,          "messageId"},
        {SenderNameRole,  "senderName"},
        {IsOutgoingRole,  "isOutgoing"},
        {IsFileRole,      "isFile"},
        {ContentRole,     "content"},
        {ExtraInfoRole,   "extraInfo"},
        {FilePathRole,    "filePath"},
        {TimeRole,        "time"},
        {IsDeliveredRole, "isDelivered"}
    };
}

void MessageListModel::setMessages(const std::vector<MessageItem> &messages) {
    beginResetModel();
    m_messages = messages;
    endResetModel();
    emit countChanged();
}

void MessageListModel::appendMessage(const MessageItem &message) {
    const int row = static_cast<int>(m_messages.size());
    beginInsertRows(QModelIndex(), row, row);
    m_messages.push_back(message);
    endInsertRows();
    emit countChanged();
}

void MessageListModel::markDelivered(const QString &messageId) {
    for (size_t i = 0; i < m_messages.size(); ++i) {
        if (m_messages[i].id == messageId && !m_messages[i].isDelivered) {
            m_messages[i].isDelivered = true;
            const QModelIndex idx = index(static_cast<int>(i));
            emit dataChanged(idx, idx, {IsDeliveredRole});
            return;
        }
    }
}

void MessageListModel::removeMessages(const QSet<QString> &messageIds) {
    if (messageIds.isEmpty() || m_messages.empty()) return;
    bool removedAny = false;
    for (int i = static_cast<int>(m_messages.size()) - 1; i >= 0; --i) {
        if (messageIds.contains(m_messages[static_cast<size_t>(i)].id)) {
            beginRemoveRows(QModelIndex(), i, i);
            m_messages.erase(m_messages.begin() + i);
            endRemoveRows();
            removedAny = true;
        }
    }
    if (removedAny) {
        emit countChanged();
    }
}

void MessageListModel::clear() {
    beginResetModel();
    m_messages.clear();
    endResetModel();
    emit countChanged();
}
