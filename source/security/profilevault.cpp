#include "profilevault.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QSysInfo>

namespace WinDrop::Security {

QString ProfileVault::profilesDir() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/profiles");
    QDir().mkpath(dir);
    return dir;
}

QString ProfileVault::profileFilePath(const QString &profileId) {
    return profilesDir() + QLatin1Char('/') + profileId + QStringLiteral(".wdv");
}

QString ProfileVault::indexFilePath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/profiles_index.json");
}

QString ProfileVault::rememberedSessionPath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/session_auto.wdv");
}

QString ProfileVault::legacyVaultPath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir + QStringLiteral("/windrop_vault_v2.wdv");
}

QByteArray ProfileVault::deviceBindingKey() {
    QByteArray hw = QSysInfo::machineUniqueId();
    if (hw.isEmpty()) {
        hw = QSysInfo::machineHostName().toUtf8() + QSysInfo::productType().toUtf8();
    }
    return CryptoEngine::sha256(hw + QByteArrayLiteral("|WinDropAutoLoginV1"));
}

void ProfileVault::migrateLegacyVaultIfNeeded() {
    const QString legacy = legacyVaultPath();
    if (!QFile::exists(legacy)) return;

    const QString targetId = QStringLiteral("default");
    const QString targetPath = profileFilePath(targetId);
    if (!QFile::exists(targetPath)) {
        QFile::rename(legacy, targetPath);
        upsertProfileIndex({targetId, QStringLiteral("Основной профиль"), QString()});
    }
}

std::vector<ProfileSummary> ProfileVault::listProfiles() {
    migrateLegacyVaultIfNeeded();
    std::vector<ProfileSummary> result;

    QFile f(indexFilePath());
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isArray()) {
            for (const QJsonValue &v : doc.array()) {
                const QJsonObject obj = v.toObject();
                ProfileSummary s;
                s.id = obj.value(QStringLiteral("id")).toString();
                s.displayName = obj.value(QStringLiteral("displayName")).toString();
                s.deviceId = obj.value(QStringLiteral("deviceId")).toString();
                if (!s.id.isEmpty() && QFile::exists(profileFilePath(s.id))) {
                    result.push_back(s);
                }
            }
        }
    }

    // Также подхватываем любые .wdv файлы в папке profiles/, если их нет в индексе
    QDir dir(profilesDir());
    const QStringList wdvFiles = dir.entryList({QStringLiteral("*.wdv")}, QDir::Files);
    for (const QString &fileName : wdvFiles) {
        const QString id = fileName.left(fileName.size() - 4);
        bool exists = false;
        for (const auto &s : result) {
            if (s.id == id) { exists = true; break; }
        }
        if (!exists) {
            result.push_back({id, id, QString()});
        }
    }

    return result;
}

bool ProfileVault::hasAnyProfile() {
    return !listProfiles().empty();
}

void ProfileVault::upsertProfileIndex(const ProfileSummary &summary) {
    auto list = listProfiles();
    bool updated = false;
    for (auto &item : list) {
        if (item.id == summary.id) {
            item.displayName = summary.displayName;
            if (!summary.deviceId.isEmpty()) item.deviceId = summary.deviceId;
            updated = true;
            break;
        }
    }
    if (!updated) {
        list.push_back(summary);
    }

    QJsonArray arr;
    for (const auto &s : list) {
        QJsonObject o;
        o[QStringLiteral("id")] = s.id;
        o[QStringLiteral("displayName")] = s.displayName;
        o[QStringLiteral("deviceId")] = s.deviceId;
        arr.append(o);
    }
    QFile f(indexFilePath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    }
}

void ProfileVault::removeFromProfileIndex(const QString &profileId) {
    auto list = listProfiles();
    QJsonArray arr;
    for (const auto &s : list) {
        if (s.id == profileId) continue;
        QJsonObject o;
        o[QStringLiteral("id")] = s.id;
        o[QStringLiteral("displayName")] = s.displayName;
        o[QStringLiteral("deviceId")] = s.deviceId;
        arr.append(o);
    }
    QFile f(indexFilePath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    }
}

bool ProfileVault::deleteProfile(const QString &profileId) {
    if (profileId.isEmpty()) return false;
    QFile::remove(profileFilePath(profileId));
    removeFromProfileIndex(profileId);
    return true;
}

bool ProfileVault::createProfile(const QString &displayName,
                                 const QString &password,
                                 bool rememberMe,
                                 QString &outError) {
    const QString trimmedName = displayName.trimmed();
    if (trimmedName.isEmpty()) {
        outError = QStringLiteral("Введите имя профиля.");
        return false;
    }
    if (password.size() < 4) {
        outError = QStringLiteral("Пароль или PIN должен содержать минимум 4 символа.");
        return false;
    }

    IdentityKeyPair kp;
    if (!CryptoEngine::generateIdentity(kp)) {
        outError = QStringLiteral("Не удалось сгенерировать криптографическую пару ключей.");
        return false;
    }

    if (!CryptoEngine::deriveVaultSessionKeys(password, m_sessionSalt, m_sessionEncKey, m_sessionMacKey)) {
        outError = QStringLiteral("Ошибка генерации ключей шифрования хранилища.");
        return false;
    }

    m_activeProfileId = kp.deviceId;
    m_identity = kp;
    m_displayName = trimmedName;
    m_friends.clear();
    m_chatHistory.clear();
    m_pending.clear();
    m_unlocked = true;

    if (!save()) {
        lock(false);
        outError = QStringLiteral("Не удалось сохранить зашифрованное хранилище на диск.");
        return false;
    }

    upsertProfileIndex({m_activeProfileId, m_displayName, m_identity.deviceId});
    if (rememberMe) {
        saveRememberedSession();
    } else {
        clearRememberedSession();
    }
    return true;
}

bool ProfileVault::parseDecryptedJson(const QByteArray &decrypted, QString &outError) {
    const QJsonDocument doc = QJsonDocument::fromJson(decrypted);
    if (!doc.isObject()) {
        outError = QStringLiteral("Некорректный формат данных профиля.");
        return false;
    }

    const QJsonObject root = doc.object();
    m_displayName = root.value(QStringLiteral("displayName")).toString(QStringLiteral("WinDrop Master"));
    m_identity.publicKeyBlob = QByteArray::fromBase64(root.value(QStringLiteral("publicKey")).toString().toLatin1());
    m_identity.privateKeyBlob = QByteArray::fromBase64(root.value(QStringLiteral("privateKey")).toString().toLatin1());
    m_identity.deviceId = CryptoEngine::deriveDeviceId(m_identity.publicKeyBlob);

    if (m_identity.publicKeyBlob.isEmpty() || m_identity.privateKeyBlob.isEmpty()) {
        outError = QStringLiteral("Ключи идентификации отсутствуют в хранилище.");
        return false;
    }

    m_friends.clear();
    const QJsonArray arr = root.value(QStringLiteral("friends")).toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject obj = v.toObject();
        SavedFriend f;
        f.chatId = obj.value(QStringLiteral("chatId")).toString();
        f.name = obj.value(QStringLiteral("name")).toString();
        f.deviceId = obj.value(QStringLiteral("deviceId")).toString();
        f.publicKey = QByteArray::fromBase64(obj.value(QStringLiteral("publicKey")).toString().toLatin1());
        f.lastIp = obj.value(QStringLiteral("lastIp")).toString();
        f.lastPort = obj.value(QStringLiteral("lastPort")).toInt(8000);
        f.isFriend = obj.value(QStringLiteral("isFriend")).toBool(true);
        f.isGroup = obj.value(QStringLiteral("isGroup")).toBool(false);
        const QJsonArray membersArr = obj.value(QStringLiteral("memberIds")).toArray();
        for (const QJsonValue &mv : membersArr) {
            f.memberIds.append(mv.toString());
        }
        f.verified = obj.value(QStringLiteral("verified")).toBool(false);
        f.lastMessage = obj.value(QStringLiteral("lastMessage")).toString();
        f.lastTime = obj.value(QStringLiteral("lastTime")).toString();
        if (!f.deviceId.isEmpty() || !f.lastIp.isEmpty() || !f.chatId.isEmpty()) {
            m_friends.push_back(f);
        }
    }

    m_pending.clear();
    const QJsonArray pendArr = root.value(QStringLiteral("pendingDeliveries")).toArray();
    for (const QJsonValue &pv : pendArr) {
        const QJsonObject po = pv.toObject();
        PendingDelivery pd;
        pd.targetChatId = po.value(QStringLiteral("targetChatId")).toString();
        pd.messageId = po.value(QStringLiteral("messageId")).toString();
        pd.isFile = po.value(QStringLiteral("isFile")).toBool(false);
        pd.textOrFilePath = po.value(QStringLiteral("payload")).toString();
        pd.isGroupContext = po.value(QStringLiteral("isGroup")).toBool(false);
        if (!pd.targetChatId.isEmpty() && !pd.textOrFilePath.isEmpty()) {
            m_pending.push_back(pd);
        }
    }

    m_chatHistory.clear();
    const QJsonObject histObj = root.value(QStringLiteral("chatHistory")).toObject();
    for (auto it = histObj.begin(); it != histObj.end(); ++it) {
        const QJsonArray msgArr = it.value().toArray();
        std::vector<MessageItem> msgs;
        msgs.reserve(static_cast<size_t>(msgArr.size()));
        for (const QJsonValue &mv : msgArr) {
            const QJsonObject mo = mv.toObject();
            MessageItem m;
            m.id = mo.value(QStringLiteral("id")).toString();
            m.senderName = mo.value(QStringLiteral("sender")).toString();
            m.senderId = mo.value(QStringLiteral("senderId")).toString();
            m.isOutgoing = mo.value(QStringLiteral("out")).toBool(false);
            m.type = static_cast<MessageType>(mo.value(QStringLiteral("type")).toInt(0));
            m.content = mo.value(QStringLiteral("text")).toString();
            m.extraInfo = mo.value(QStringLiteral("extra")).toString();
            m.filePath = mo.value(QStringLiteral("path")).toString();
            m.time = mo.value(QStringLiteral("time")).toString();
            m.isDelivered = mo.value(QStringLiteral("deliv")).toBool(true);
            msgs.push_back(m);
        }
        m_chatHistory.insert(it.key(), std::move(msgs));
    }

    return true;
}

bool ProfileVault::unlockProfile(const QString &profileId,
                                 const QString &password,
                                 bool rememberMe,
                                 QString &outError) {
    migrateLegacyVaultIfNeeded();
    QString targetId = profileId;
    if (targetId.isEmpty()) {
        const auto list = listProfiles();
        if (list.empty()) {
            outError = QStringLiteral("Профили не найдены.");
            return false;
        }
        targetId = list.front().id;
    }

    QFile file(profileFilePath(targetId));
    if (!file.open(QIODevice::ReadOnly)) {
        outError = QStringLiteral("Файл выбранного профиля не найден.");
        return false;
    }
    const QByteArray encrypted = file.readAll();
    file.close();

    QByteArray decrypted;
    QByteArray salt, encKey, macKey;
    if (!CryptoEngine::decryptVault(encrypted, password, decrypted, &salt, &encKey, &macKey)) {
        outError = QStringLiteral("Неверный пароль или повреждён файл профиля.");
        return false;
    }

    if (!parseDecryptedJson(decrypted, outError)) {
        return false;
    }

    m_activeProfileId = targetId;
    m_sessionSalt = salt;
    m_sessionEncKey = encKey;
    m_sessionMacKey = macKey;
    m_unlocked = true;

    upsertProfileIndex({m_activeProfileId, m_displayName, m_identity.deviceId});
    if (rememberMe) {
        saveRememberedSession();
    } else {
        clearRememberedSession();
    }
    return true;
}

bool ProfileVault::tryAutoLogin() {
    migrateLegacyVaultIfNeeded();

    QFile sf(rememberedSessionPath());
    if (!sf.open(QIODevice::ReadOnly)) return false;
    const QByteArray wrapped = sf.readAll();
    sf.close();

    const QByteArray devKey = deviceBindingKey();
    const QByteArray devMac = CryptoEngine::sha256(devKey + QByteArrayLiteral("|MAC"));

    QByteArray sessionJson;
    if (!CryptoEngine::decryptVaultWithKeys(wrapped, devKey, devMac, sessionJson)) {
        return false;
    }

    const QJsonDocument sdoc = QJsonDocument::fromJson(sessionJson);
    if (!sdoc.isObject()) return false;
    const QJsonObject so = sdoc.object();

    const QString profileId = so.value(QStringLiteral("profileId")).toString();
    const QByteArray salt = QByteArray::fromBase64(so.value(QStringLiteral("salt")).toString().toLatin1());
    const QByteArray encKey = QByteArray::fromBase64(so.value(QStringLiteral("enc")).toString().toLatin1());
    const QByteArray macKey = QByteArray::fromBase64(so.value(QStringLiteral("mac")).toString().toLatin1());

    if (profileId.isEmpty() || salt.size() != 16 || encKey.size() != 32 || macKey.size() != 32) {
        return false;
    }

    QFile vf(profileFilePath(profileId));
    if (!vf.open(QIODevice::ReadOnly)) return false;
    const QByteArray encrypted = vf.readAll();
    vf.close();

    QByteArray decrypted;
    if (!CryptoEngine::decryptVaultWithKeys(encrypted, encKey, macKey, decrypted)) {
        return false;
    }

    QString err;
    if (!parseDecryptedJson(decrypted, err)) {
        return false;
    }

    m_activeProfileId = profileId;
    m_sessionSalt = salt;
    m_sessionEncKey = encKey;
    m_sessionMacKey = macKey;
    m_unlocked = true;

    upsertProfileIndex({m_activeProfileId, m_displayName, m_identity.deviceId});
    return true;
}

void ProfileVault::saveRememberedSession() const {
    if (!m_unlocked || m_activeProfileId.isEmpty()) return;

    QJsonObject so;
    so[QStringLiteral("profileId")] = m_activeProfileId;
    so[QStringLiteral("salt")] = QString::fromLatin1(m_sessionSalt.toBase64());
    so[QStringLiteral("enc")] = QString::fromLatin1(m_sessionEncKey.toBase64());
    so[QStringLiteral("mac")] = QString::fromLatin1(m_sessionMacKey.toBase64());

    const QByteArray devKey = deviceBindingKey();
    const QByteArray devMac = CryptoEngine::sha256(devKey + QByteArrayLiteral("|MAC"));
    const QByteArray salt = CryptoEngine::randomBytes(16);
    const QByteArray wrapped = CryptoEngine::encryptVaultWithKeys(
        QJsonDocument(so).toJson(QJsonDocument::Compact), salt, devKey, devMac);

    if (wrapped.isEmpty()) return;
    QFile sf(rememberedSessionPath());
    if (sf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        sf.write(wrapped);
    }
}

void ProfileVault::clearRememberedSession() {
    QFile::remove(rememberedSessionPath());
}

bool ProfileVault::importVaultFromFile(const QString &sourcePathOrUri,
                                       const QString &password,
                                       bool rememberMe,
                                       QString &outError) {
    QFile src(sourcePathOrUri);
    if (!src.open(QIODevice::ReadOnly)) {
        outError = QStringLiteral("Не удалось открыть выбранный файл профиля.");
        return false;
    }
    const QByteArray encrypted = src.readAll();
    src.close();

    QByteArray decrypted;
    QByteArray salt, encKey, macKey;
    if (!CryptoEngine::decryptVault(encrypted, password, decrypted, &salt, &encKey, &macKey)) {
        outError = QStringLiteral("Неверный пароль от импортируемого профиля или неверный формат .wdv.");
        return false;
    }

    if (!parseDecryptedJson(decrypted, outError)) {
        return false;
    }

    m_activeProfileId = m_identity.deviceId;
    m_sessionSalt = salt;
    m_sessionEncKey = encKey;
    m_sessionMacKey = macKey;
    m_unlocked = true;

    if (!save()) {
        lock(false);
        outError = QStringLiteral("Не удалось сохранить импортированный профиль.");
        return false;
    }

    upsertProfileIndex({m_activeProfileId, m_displayName, m_identity.deviceId});
    if (rememberMe) {
        saveRememberedSession();
    } else {
        clearRememberedSession();
    }
    return true;
}

bool ProfileVault::exportCurrentVault(const QString &targetFilePath, QString &outError) const {
    if (!m_unlocked || m_activeProfileId.isEmpty()) {
        outError = QStringLiteral("Сначала войдите в профиль.");
        return false;
    }
    if (!save()) {
        outError = QStringLiteral("Не удалось актуализировать файл профиля перед экспортом.");
        return false;
    }

    QFile src(profileFilePath(m_activeProfileId));
    if (!src.open(QIODevice::ReadOnly)) {
        outError = QStringLiteral("Не найден исходный файл профиля.");
        return false;
    }
    const QByteArray data = src.readAll();
    src.close();

    QFile dst(targetFilePath);
    if (!dst.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        outError = QStringLiteral("Не удалось записать файл экспорта.");
        return false;
    }
    dst.write(data);
    dst.flush();
    dst.close();
    return true;
}

void ProfileVault::lock(bool clearAutoLogin) {
    if (clearAutoLogin) {
        clearRememberedSession();
    }
    m_unlocked = false;
    m_activeProfileId.clear();
    m_sessionSalt.fill('\0');   m_sessionSalt.clear();
    m_sessionEncKey.fill('\0'); m_sessionEncKey.clear();
    m_sessionMacKey.fill('\0'); m_sessionMacKey.clear();
    m_identity.privateKeyBlob.fill('\0');
    m_identity.privateKeyBlob.clear();
    m_identity.publicKeyBlob.clear();
    m_identity.deviceId.clear();
    m_friends.clear();
    m_chatHistory.clear();
    m_pending.clear();
}

bool ProfileVault::save() const {
    if (!m_unlocked || m_activeProfileId.isEmpty() ||
        m_sessionEncKey.size() != 32 || m_sessionMacKey.size() != 32) {
        return false;
    }

    QJsonObject root;
    root[QStringLiteral("version")] = 3;
    root[QStringLiteral("displayName")] = m_displayName;
    root[QStringLiteral("deviceId")] = m_identity.deviceId;
    root[QStringLiteral("publicKey")] = QString::fromLatin1(m_identity.publicKeyBlob.toBase64());
    root[QStringLiteral("privateKey")] = QString::fromLatin1(m_identity.privateKeyBlob.toBase64());

    QJsonArray friendsArr;
    for (const auto &f : m_friends) {
        QJsonObject obj;
        obj[QStringLiteral("chatId")] = f.chatId;
        obj[QStringLiteral("name")] = f.name;
        obj[QStringLiteral("deviceId")] = f.deviceId;
        obj[QStringLiteral("publicKey")] = QString::fromLatin1(f.publicKey.toBase64());
        obj[QStringLiteral("lastIp")] = f.lastIp;
        obj[QStringLiteral("lastPort")] = f.lastPort;
        obj[QStringLiteral("isFriend")] = f.isFriend;
        obj[QStringLiteral("isGroup")] = f.isGroup;
        QJsonArray mArr;
        for (const QString &mid : f.memberIds) mArr.append(mid);
        obj[QStringLiteral("memberIds")] = mArr;
        obj[QStringLiteral("verified")] = f.verified;
        obj[QStringLiteral("lastMessage")] = f.lastMessage;
        obj[QStringLiteral("lastTime")] = f.lastTime;
        friendsArr.append(obj);
    }
    root[QStringLiteral("friends")] = friendsArr;

    QJsonArray pendArr;
    for (const auto &pd : m_pending) {
        QJsonObject po;
        po[QStringLiteral("targetChatId")] = pd.targetChatId;
        po[QStringLiteral("messageId")] = pd.messageId;
        po[QStringLiteral("isFile")] = pd.isFile;
        po[QStringLiteral("payload")] = pd.textOrFilePath;
        po[QStringLiteral("isGroup")] = pd.isGroupContext;
        pendArr.append(po);
    }
    root[QStringLiteral("pendingDeliveries")] = pendArr;

    QJsonObject histObj;
    for (auto it = m_chatHistory.constBegin(); it != m_chatHistory.constEnd(); ++it) {
        const auto &msgs = it.value();
        if (msgs.empty()) continue;

        QJsonArray msgArr;
        const size_t startIdx = (msgs.size() > 500) ? (msgs.size() - 500) : 0;
        for (size_t i = startIdx; i < msgs.size(); ++i) {
            const auto &m = msgs[i];
            QJsonObject mo;
            mo[QStringLiteral("id")] = m.id;
            mo[QStringLiteral("sender")] = m.senderName;
            mo[QStringLiteral("senderId")] = m.senderId;
            mo[QStringLiteral("out")] = m.isOutgoing;
            mo[QStringLiteral("type")] = static_cast<int>(m.type);
            mo[QStringLiteral("text")] = m.content;
            mo[QStringLiteral("extra")] = m.extraInfo;
            if (!m.filePath.isEmpty()) mo[QStringLiteral("path")] = m.filePath;
            mo[QStringLiteral("time")] = m.time;
            mo[QStringLiteral("deliv")] = m.isDelivered;
            msgArr.append(mo);
        }
        histObj[it.key()] = msgArr;
    }
    root[QStringLiteral("chatHistory")] = histObj;

    const QByteArray jsonBytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    const QByteArray encrypted = CryptoEngine::encryptVaultWithKeys(
        jsonBytes, m_sessionSalt, m_sessionEncKey, m_sessionMacKey);
    if (encrypted.isEmpty()) return false;

    const QString path = profileFilePath(m_activeProfileId);
    const QString tmpPath = path + QStringLiteral(".tmp");
    QFile file(tmpPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(encrypted);
    file.flush();
    file.close();

    QFile::remove(path);
    return QFile::rename(tmpPath, path);
}

void ProfileVault::setDisplayName(const QString &name) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed == m_displayName) return;
    m_displayName = trimmed;
    save();
    upsertProfileIndex({m_activeProfileId, m_displayName, m_identity.deviceId});
}

void ProfileVault::setFriends(const std::vector<SavedFriend> &friends) {
    m_friends = friends;
    save();
}

void ProfileVault::setChatHistory(const QHash<QString, std::vector<MessageItem>> &history) {
    m_chatHistory = history;
    save();
}

void ProfileVault::setPendingDeliveries(const std::vector<PendingDelivery> &pending) {
    m_pending = pending;
    save();
}

QString ProfileVault::generateInviteCode(const QString &currentIp, int currentPort) const {
    if (!m_unlocked || m_identity.publicKeyBlob.isEmpty()) return {};

    QJsonObject obj;
    obj[QStringLiteral("n")] = m_displayName;
    obj[QStringLiteral("id")] = m_identity.deviceId;
    obj[QStringLiteral("pk")] = QString::fromLatin1(m_identity.publicKeyBlob.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    obj[QStringLiteral("ip")] = currentIp;
    obj[QStringLiteral("p")] = currentPort;

    const QByteArray raw = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    const QByteArray encoded = raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QStringLiteral("WD1:") + QString::fromLatin1(encoded);
}

bool ProfileVault::parseInviteCode(const QString &code, InvitePayload &outPayload, QString &outError) {
    const QString trimmed = code.trimmed();
    if (!trimmed.startsWith(QStringLiteral("WD1:"))) {
        outError = QStringLiteral("Код приглашения должен начинаться с «WD1:».");
        return false;
    }

    const QByteArray decoded = QByteArray::fromBase64(
        trimmed.mid(4).toLatin1(),
        QByteArray::Base64UrlEncoding);
    const QJsonDocument doc = QJsonDocument::fromJson(decoded);
    if (!doc.isObject()) {
        outError = QStringLiteral("Повреждённый или неверный код приглашения.");
        return false;
    }

    const QJsonObject obj = doc.object();
    const QByteArray pubKey = QByteArray::fromBase64(
        obj.value(QStringLiteral("pk")).toString().toLatin1(),
        QByteArray::Base64UrlEncoding);
    const QString claimedId = obj.value(QStringLiteral("id")).toString();
    const QString derivedId = CryptoEngine::deriveDeviceId(pubKey);

    if (pubKey.isEmpty() || derivedId.isEmpty() || claimedId != derivedId) {
        outError = QStringLiteral("Ключ в коде приглашения не прошёл проверку целостности.");
        return false;
    }

    outPayload.name = obj.value(QStringLiteral("n")).toString(derivedId);
    outPayload.deviceId = derivedId;
    outPayload.publicKey = pubKey;
    outPayload.ip = obj.value(QStringLiteral("ip")).toString();
    outPayload.port = obj.value(QStringLiteral("p")).toInt(8000);
    return true;
}

} // namespace WinDrop::Security
