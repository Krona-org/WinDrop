#include "appcontroller.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJSEngine>
#include <QMetaObject>
#include <QQmlEngine>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVariantMap>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <jni.h>
#endif

static std::atomic<AppController *> g_appControllerInstance{nullptr};

#ifdef Q_OS_ANDROID
extern "C" JNIEXPORT jboolean JNICALL Java_org_windrop_app_WinDropActivity_nativeHandleBack(JNIEnv *, jclass) {
    return AppController::handleNativeAndroidBack() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_org_windrop_app_WinDropActivity_nativeSetKeyboardHeight(JNIEnv *, jclass,
                                                                                               jint heightDp) {
    AppController::setNativeKeyboardHeight(static_cast<int>(heightDp));
}

extern "C" JNIEXPORT void JNICALL Java_org_windrop_app_WinDropActivity_nativeOnShareReceived(JNIEnv *env, jclass,
                                                                                             jobjectArray jPaths,
                                                                                             jstring jText) {
    QStringList paths;
    if (jPaths) {
        const jsize len = env->GetArrayLength(jPaths);
        for (jsize i = 0; i < len; ++i) {
            auto jItem = static_cast<jstring>(env->GetObjectArrayElement(jPaths, i));
            if (jItem) {
                const char *utf = env->GetStringUTFChars(jItem, nullptr);
                if (utf) {
                    paths.push_back(QString::fromUtf8(utf));
                    env->ReleaseStringUTFChars(jItem, utf);
                }
                env->DeleteLocalRef(jItem);
            }
        }
    }
    QString text;
    if (jText) {
        const char *utf = env->GetStringUTFChars(jText, nullptr);
        if (utf) {
            text = QString::fromUtf8(utf);
            env->ReleaseStringUTFChars(jText, utf);
        }
    }
    AppController::handleNativeAndroidShare(paths, text);
}

extern "C" JNIEXPORT void JNICALL Java_org_windrop_app_WinDropActivity_nativeOnStorageAccessChanged(JNIEnv *env, jclass,
                                                                                                    jboolean granted,
                                                                                                    jstring jDir) {
    QString dir;
    if (jDir) {
        const char *utf = env->GetStringUTFChars(jDir, nullptr);
        if (utf) {
            dir = QString::fromUtf8(utf);
            env->ReleaseStringUTFChars(jDir, utf);
        }
    }
    AppController::handleNativeStorageAccessChanged(granted == JNI_TRUE, dir);
}
#endif

AppController *AppController::create(QQmlEngine *qmlEngine, QJSEngine *jsEngine) {
    Q_UNUSED(qmlEngine);
    Q_UNUSED(jsEngine);
    AppController *inst = g_appControllerInstance.load();
    Q_ASSERT(inst != nullptr);
    QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);
    return inst;
}

AppController::AppController(QObject *parent)
    : QObject(parent), m_deviceModel(new DeviceListModel(this)), m_chatModel(new ChatListModel(this)),
      m_messageModel(new MessageListModel(this)), m_auditModel(new WinDrop::Audit::AuditLogModel(this)) {
    g_appControllerInstance.store(this);
    m_server = new WinDrop::Net::Server(this);
#ifdef Q_OS_ANDROID
    m_androidStorageGranted = QJniObject::callStaticMethod<jboolean>("org/windrop/app/WinDropActivity",
                                                                     "hasAllFilesAccess", "()Z") == JNI_TRUE;
    if (m_androidStorageGranted) {
        const QJniObject jPub = QJniObject::callStaticObjectMethod("org/windrop/app/WinDropActivity",
                                                                   "getPublicWinDropDir", "()Ljava/lang/String;");
        const QString pubDir = jPub.isValid() ? jPub.toString() : QString();
        if (!pubDir.isEmpty()) {
            m_server->setDownloadFolder(pubDir);
        }
        m_downloadFolder = QStringLiteral("Download / WinDrop");
    } else {
        m_downloadFolder = QStringLiteral("Download / WinDrop (нужен доступ)");
    }
#else
    m_downloadFolder = QDir::toNativeSeparators(m_server->getDownloadFolder());
#endif
    m_localIp = WinDrop::Net::Server::getLocalIpAddress();

    // Подтверждение входящего файла: от друзей (при включённом quickSaveFriends) принимаем автоматически по крипто-ID!
    // Для остальных отправителей запросы выстраиваются в строгую FIFO-очередь без перезаписи диалога.
    m_server->setConfirmCallback([this](const QString &fileName, uint64_t size, const QString &sender,
                                        const QString &senderIp, const QString &senderDeviceId) -> bool {
        bool autoAcceptFriend = false;
        QMetaObject::invokeMethod(
            this,
            [this, senderIp, senderDeviceId, &autoAcceptFriend]() {
                autoAcceptFriend =
                    m_quickSaveFriends && m_chatModel && m_chatModel->isKnownFriend(senderIp, senderDeviceId);
            },
            Qt::BlockingQueuedConnection);

        if (autoAcceptFriend) {
            return true;
        }

        auto req = std::make_shared<PendingConfirm>();
        req->fileName = fileName;
        req->sizeStr = formatSize(size);
        req->sender = sender;

        {
            std::lock_guard<std::mutex> lock(m_confirmMutex);
            if (m_shuttingDown)
                return false;
            m_confirmQueue.push_back(req);
        }

        // Обновляем окно подтверждения в UI-потоке (показываем первый в очереди + счётчик ожидающих)
        QMetaObject::invokeMethod(
            this,
            [this]() {
                QString fn, sz, snd;
                size_t qSize = 0;
                {
                    std::lock_guard<std::mutex> lock(m_confirmMutex);
                    qSize = m_confirmQueue.size();
                    if (qSize > 0) {
                        const auto &front = m_confirmQueue.front();
                        fn = front->fileName;
                        sz = front->sizeStr;
                        snd = (qSize > 1) ? QStringLiteral("%1 (+%2 в очереди)").arg(front->sender).arg(qSize - 1)
                                          : front->sender;
                    }
                }
                if (qSize > 0) {
                    m_incomingFileName = fn;
                    m_incomingFileSize = sz;
                    m_incomingSender = snd;
                    m_incomingPromptVisible = true;
                    emit incomingPromptChanged();
                }
            },
            Qt::QueuedConnection);

        std::unique_lock<std::mutex> lock(m_confirmMutex);
        m_confirmCv.wait(lock, [this, &req]() { return req->decided || m_shuttingDown; });
        return !m_shuttingDown && req->accepted;
    });

    connect(m_server, &WinDrop::Net::Server::transferSessionStarted, this,
            [this](uint64_t transferId, const QString &fileName, uint64_t totalBytes, const QString &sender) {
                startTransferSession(QStringLiteral("in_%1").arg(transferId), QStringLiteral("Приём от %1").arg(sender),
                                     fileName, formatSize(totalBytes), totalBytes);
            });

    connect(m_server, &WinDrop::Net::Server::transferSessionProgress, this,
            [this](uint64_t transferId, const QString &fileName, uint64_t receivedBytes, uint64_t totalBytes) {
                updateTransferSession(QStringLiteral("in_%1").arg(transferId), receivedBytes, totalBytes, fileName);
            });

    connect(m_server, &WinDrop::Net::Server::transferSessionFinished, this,
            [this](uint64_t transferId, const QString &statusText, bool success) {
                finishTransferSession(QStringLiteral("in_%1").arg(transferId), statusText, success);
            });

    connect(m_server, &WinDrop::Net::Server::fileTransferCompletedFrom, this,
            [this](const QString &fileName, const QString &savedPath, uint64_t totalBytes, const QString &sender,
                   const QString &senderIp, const QString &senderDeviceId) {
                // Отображаем полученный файл прямо в переписке с отправителем
                const QString targetChatId = m_chatModel->ensurePeerChat(sender, senderIp, senderDeviceId, 8000);
                MessageItem msg;
                msg.id = QStringLiteral("in_file_%1_%2")
                             .arg(QDateTime::currentMSecsSinceEpoch())
                             .arg(QRandomGenerator::global()->generate() & 0xFFFF);
                msg.senderName = sender.isEmpty() ? senderIp : sender;
                msg.senderId = senderDeviceId.isEmpty() ? senderIp : senderDeviceId;
                msg.isOutgoing = false;
                msg.type = MessageType::File;
                msg.content = fileName;
                msg.extraInfo = formatSize(totalBytes);
                msg.filePath = savedPath;
                msg.time = QTime::currentTime().toString(QStringLiteral("HH:mm"));
                msg.isDelivered = true;

                const bool isViewingThisChat = (m_currentTabIndex == 0 && m_activeChatId == targetChatId);
                recordChatMessage(targetChatId, msg, !isViewingThisChat);
                emit trayNotificationRequested(QStringLiteral("Файл от %1").arg(msg.senderName),
                                               QStringLiteral("%1 (%2)").arg(fileName, msg.extraInfo));
                emit activeChatChanged();
            });

    connect(m_server, &WinDrop::Net::Server::folderTransferCompletedFrom, this,
            [this](const QString &folderName, const QString &savedPath, uint64_t totalBytes, uint32_t verifiedFiles,
                   uint32_t corruptedFiles, bool rootHashMatch, const QString &sender, const QString &senderIp,
                   const QString &senderDeviceId) {
                const QString integrityTag = (corruptedFiles == 0 && rootHashMatch)
                                                 ? QStringLiteral("SHA-256 ✓")
                                                 : QStringLiteral("повреждено: %1").arg(corruptedFiles);

                const QString targetChatId = m_chatModel->ensurePeerChat(sender, senderIp, senderDeviceId, 8000);
                MessageItem msg;
                msg.id = QStringLiteral("in_dir_%1_%2")
                             .arg(QDateTime::currentMSecsSinceEpoch())
                             .arg(QRandomGenerator::global()->generate() & 0xFFFF);
                msg.senderName = sender.isEmpty() ? senderIp : sender;
                msg.senderId = senderDeviceId.isEmpty() ? senderIp : senderDeviceId;
                msg.isOutgoing = false;
                msg.type = MessageType::File;
                msg.content = QStringLiteral("📁 %1").arg(folderName);
                msg.extraInfo =
                    QStringLiteral("%1 файлов • %2 • %3").arg(verifiedFiles).arg(formatSize(totalBytes), integrityTag);
                msg.filePath = savedPath;
                msg.time = QTime::currentTime().toString(QStringLiteral("HH:mm"));
                msg.isDelivered = true;

                const bool isViewingThisChat = (m_currentTabIndex == 0 && m_activeChatId == targetChatId);
                recordChatMessage(targetChatId, msg, !isViewingThisChat);
                emit trayNotificationRequested(QStringLiteral("Каталог от %1").arg(msg.senderName),
                                               QStringLiteral("📁 %1 (%2 файлов)").arg(folderName).arg(verifiedFiles));
                emit activeChatChanged();
            });

    connect(m_server, &WinDrop::Net::Server::textMessageReceivedFrom, this,
            [this](const QString &sender, const QString &senderIp, const QString &senderDeviceId, const QString &text,
                   bool isBroadcast) {
                const QString targetChatId = isBroadcast
                                                 ? QStringLiteral("broadcast")
                                                 : m_chatModel->ensurePeerChat(sender, senderIp, senderDeviceId, 8000);

                MessageItem msg;
                msg.id = QStringLiteral("in_%1").arg(QDateTime::currentMSecsSinceEpoch());
                msg.senderName = sender.isEmpty() ? senderIp : sender;
                msg.senderId = senderDeviceId.isEmpty() ? senderIp : senderDeviceId;
                msg.isOutgoing = false;
                msg.type = MessageType::Text;
                msg.content = text;
                msg.time = QTime::currentTime().toString(QStringLiteral("HH:mm"));
                msg.isDelivered = true;

                const bool isViewingThisChat = (m_currentTabIndex == 0 && m_activeChatId == targetChatId);
                recordChatMessage(targetChatId, msg, !isViewingThisChat);
                emit trayNotificationRequested(isBroadcast ? QStringLiteral("Общий чат • %1").arg(msg.senderName)
                                                           : msg.senderName,
                                               text.left(120));
                emit activeChatChanged();
            });

    m_client = new WinDrop::Net::Client(this);

    connect(m_client, &WinDrop::Net::Client::transferProgress, this, [this](uint64_t sent, uint64_t total) {
        updateTransferSession(QStringLiteral("out_client"), sent, total);
    });

    connect(m_client, &WinDrop::Net::Client::transferCompleted, this, [this](const QString &, uint64_t) {
        if (m_fileJobRunning && !m_currentFileJob.messageId.isEmpty()) {
            markMessageDeliveredInHistory(m_currentFileJob.chatId, m_currentFileJob.messageId);
        }
        m_fileJobRunning = false;
        if (!m_fileQueue.empty()) {
            processNextFileJob();
        } else {
            finishTransferSession(QStringLiteral("out_client"), QStringLiteral("✓ Успешно отправлено!"), true);
        }
    });

    connect(m_client, &WinDrop::Net::Client::transferFailed, this, [this](const QString &err) {
        m_fileJobRunning = false;
        if (!m_fileQueue.empty()) {
            processNextFileJob();
        } else {
            finishTransferSession(QStringLiteral("out_client"), QString(), false);
        }
        emit notificationRequested(QStringLiteral("Передача отклонена"), err, true);
    });

    m_discovery = new WinDrop::Net::DiscoveryService(this);
    connect(m_discovery, &WinDrop::Net::DiscoveryService::devicesUpdated, this,
            [this](const std::vector<DeviceItem> &devs) {
                m_discoveredDevices = devs;
                m_deviceModel->setDiscoveredDevices(devs);
                const bool dhcpChanged = m_chatModel->syncDiscoveredDevices(devs);
                if (dhcpChanged) {
                    persistFriendsToVault();
                }
                flushPendingDeliveries();
                emit activeChatChanged();
            });

    // Автовход, если ранее была отмечена галочка «Запомнить меня»
    if (m_vault.tryAutoLogin()) {
        finishUnlockInitialization(
            QStringLiteral("Автовход в профиль «%1» («Запомнить меня»)").arg(m_vault.displayName()));
    }

#ifdef Q_OS_ANDROID
    // Если приложение было запущено через системное «Поделиться → WinDrop», забираем отложенные файлы
    QJniObject::callStaticMethod<void>("org/windrop/app/WinDropActivity", "dispatchPendingShareIfAny", "()V");
#endif
}

AppController::~AppController() {
    AppController *expected = this;
    g_appControllerInstance.compare_exchange_strong(expected, nullptr);
    {
        std::lock_guard<std::mutex> lock(m_confirmMutex);
        m_shuttingDown = true;
        for (auto &req : m_confirmQueue) {
            req->accepted = false;
            req->decided = true;
        }
        m_confirmQueue.clear();
    }
    m_confirmCv.notify_all();

    stopNetworkServices();
    // При обычном закрытии приложения сохраняем сессию «Запомнить меня»
    m_vault.lock(false);
}

// ======================== P2P Auth & Vault ========================

QVariantList AppController::profiles() const {
    QVariantList list;
    const auto all = WinDrop::Security::ProfileVault::listProfiles();
    for (const auto &p : all) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), p.id);
        item.insert(QStringLiteral("displayName"), p.displayName);
        item.insert(QStringLiteral("deviceId"), p.deviceId);
        list.push_back(item);
    }
    return list;
}

QString AppController::myInviteCode() const {
    if (!m_vault.isUnlocked())
        return {};
    return m_vault.generateInviteCode(m_localIp, serverPort());
}

void AppController::finishUnlockInitialization(const QString &auditMessage) {
    m_authError.clear();
    emit authErrorChanged();

    m_deviceAlias = m_vault.displayName();
    emit deviceAliasChanged();

    m_chatHistory = m_vault.chatHistory();
    m_pendingDeliveries = m_vault.pendingDeliveries();
    m_chatModel->loadFromSavedFriends(m_vault.friends());
    selectChat(QStringLiteral("broadcast"));
    startNetworkServices();

    WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("AUTH"), QStringLiteral("SUCCESS"),
                                                m_vault.identity().deviceId, auditMessage);

    emit profilesChanged();
    emit authStateChanged();
}

bool AppController::createProfile(const QString &displayName, const QString &password, const QString &confirmPassword,
                                  bool rememberMe) {
    if (password != confirmPassword) {
        m_authError = QStringLiteral("Пароли не совпадают.");
        emit authErrorChanged();
        return false;
    }

    QString err;
    if (!m_vault.createProfile(displayName, password, rememberMe, err)) {
        m_authError = err;
        emit authErrorChanged();
        return false;
    }

    finishUnlockInitialization(
        QStringLiteral("Создан новый криптопрофиль «%1» (Ed25519 + ChaCha20-HMAC)").arg(m_vault.displayName()));
    return true;
}

bool AppController::unlockProfile(const QString &profileId, const QString &password, bool rememberMe) {
    QString err;
    if (!m_vault.unlockProfile(profileId, password, rememberMe, err)) {
        m_authError = err;
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("AUTH"), QStringLiteral("WARN"), profileId.isEmpty() ? QStringLiteral("local") : profileId,
            QStringLiteral("Неудачная попытка разблокировки профиля: неверный пароль"));
        emit authErrorChanged();
        return false;
    }

    finishUnlockInitialization(QStringLiteral("Профиль «%1» успешно разблокирован").arg(m_vault.displayName()));
    return true;
}

bool AppController::importProfile(const QUrl &fileUrl, const QString &password, bool rememberMe) {
    const QString sourcePath = fileUrl.isLocalFile() ? fileUrl.toLocalFile() : fileUrl.toString();
    if (sourcePath.isEmpty()) {
        m_authError = QStringLiteral("Выберите файл профиля (.wdv).");
        emit authErrorChanged();
        return false;
    }

    QString err;
    if (!m_vault.importVaultFromFile(sourcePath, password, rememberMe, err)) {
        m_authError = err;
        WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("AUTH"), QStringLiteral("WARN"),
                                                    QStringLiteral("import"),
                                                    QStringLiteral("Ошибка импорта профиля .wdv: %1").arg(err));
        emit authErrorChanged();
        return false;
    }

    finishUnlockInitialization(QStringLiteral("Импортирован профиль «%1» (%2) с другого устройства")
                                   .arg(m_vault.displayName(), m_vault.identity().deviceId));
    return true;
}

void AppController::exportProfileToDownloads() {
    if (!m_vault.isUnlocked())
        return;

    // Перед экспортом гарантированно сохраняем самые свежие чаты и друзей
    persistFriendsToVault();

    QString safeName = m_deviceAlias;
    safeName.replace(QRegularExpression(QStringLiteral("[^\\w\\-А-Яа-яЁё]+")), QStringLiteral("_"));
    safeName = safeName.trimmed();
    if (safeName.isEmpty())
        safeName = QStringLiteral("WinDrop_Profile");
    const QString fileName = QStringLiteral("%1_%2.wdv").arg(safeName, myDeviceId());

    QString err;
#ifdef Q_OS_ANDROID
    const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(cacheDir);
    const QString tmpPath = QDir(cacheDir).filePath(fileName);
    if (!m_vault.exportCurrentVault(tmpPath, err)) {
        emit notificationRequested(QStringLiteral("Ошибка экспорта"), err, true);
        return;
    }
    QJniObject jSrc = QJniObject::fromString(tmpPath);
    QJniObject jName = QJniObject::fromString(fileName);
    QJniObject uriObj = QJniObject::callStaticObjectMethod("org/windrop/app/WinDropActivity", "saveToPublicDownloads",
                                                           "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                                                           jSrc.object<jstring>(), jName.object<jstring>());
    QFile::remove(tmpPath);

    const QString contentUri = uriObj.isValid() ? uriObj.toString() : QString();
    if (contentUri.isEmpty()) {
        emit notificationRequested(QStringLiteral("Ошибка экспорта"),
                                   QStringLiteral("Не удалось сохранить файл профиля в «Загрузки/WinDrop»."), true);
        return;
    }

    WinDrop::Audit::AuditLogger::instance().log(
        QStringLiteral("AUTH"), QStringLiteral("INFO"), myDeviceId(),
        QStringLiteral("Профиль «%1» экспортирован в Загрузки/WinDrop/%2").arg(m_deviceAlias, fileName));

    emit notificationRequested(
        QStringLiteral("Профиль экспортирован"),
        QStringLiteral("Файл «%1» сохранён в папку «Загрузки/WinDrop».\n\nПередайте его на компьютер или другой "
                       "телефон (можно прямо через WinDrop) и на экране входа нажмите «Импорт .wdv» — введите ваш "
                       "мастер-пароль, и вы войдёте в этот же аккаунт со всеми ключами, друзьями и перепиской.")
            .arg(fileName),
        false);
#else
    QDir outDir(m_downloadFolder);
    if (!outDir.exists())
        outDir.mkpath(QStringLiteral("."));
    const QString targetPath = QDir::toNativeSeparators(outDir.filePath(fileName));
    if (!m_vault.exportCurrentVault(targetPath, err)) {
        emit notificationRequested(QStringLiteral("Ошибка экспорта"), err, true);
        return;
    }

    WinDrop::Audit::AuditLogger::instance().log(
        QStringLiteral("AUTH"), QStringLiteral("INFO"), myDeviceId(),
        QStringLiteral("Профиль «%1» экспортирован в %2").arg(m_deviceAlias, targetPath));

    emit notificationRequested(QStringLiteral("Профиль экспортирован"),
                               QStringLiteral("Зашифрованный профиль сохранён:\n%1\n\nПередайте этот файл на телефон "
                                              "или другой ПК и на экране входа выберите «Импорт .wdv». Введите ваш "
                                              "мастер-пароль — откроется этот же аккаунт со всеми друзьями и историей.")
                                   .arg(targetPath),
                               false);
#endif
}

bool AppController::deleteLocalProfile(const QString &profileId) {
    if (profileId.isEmpty())
        return false;
    if (m_vault.isUnlocked() && m_vault.activeProfileId() == profileId) {
        lockProfile();
    }
    const bool ok = WinDrop::Security::ProfileVault::deleteProfile(profileId);
    if (ok) {
        WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("AUTH"), QStringLiteral("INFO"), profileId,
                                                    QStringLiteral("Локальный профиль удалён с устройства"));
        emit profilesChanged();
        emit authStateChanged();
    }
    return ok;
}

void AppController::lockProfile() {
    const QString prevId = myDeviceId();
    stopNetworkServices();
    // Явный выход / смена аккаунта сбрасывает «Запомнить меня»
    m_vault.lock(true);
    m_pendingDeliveries.clear();
    m_fileQueue.clear();
    m_fileJobRunning = false;
    WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("AUTH"), QStringLiteral("INFO"), prevId,
                                                QStringLiteral("Выход из аккаунта, ключи очищены из памяти"));
    m_chatHistory.clear();
    m_messageModel->clear();
    m_chatModel->resetToDefault();
    m_discoveredDevices.clear();
    m_deviceModel->setDiscoveredDevices({});
    m_activeChatId = QStringLiteral("broadcast");
    m_authError.clear();

    emit authErrorChanged();
    emit activeChatChanged();
    emit profilesChanged();
    emit authStateChanged();
}

void AppController::clearAuthError() {
    if (!m_authError.isEmpty()) {
        m_authError.clear();
        emit authErrorChanged();
    }
}

void AppController::copyInviteCode() {
    const QString code = myInviteCode();
    if (code.isEmpty())
        return;
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(code);
        emit notificationRequested(
            QStringLiteral("Код-приглашение скопирован"),
            QStringLiteral("Передайте этот код другу — он содержит ваш криптографический ключ и ID (%1).")
                .arg(myDeviceId()),
            false);
    }
}

void AppController::copyDeviceId() {
    const QString id = myDeviceId();
    if (id.isEmpty())
        return;
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(id);
        emit notificationRequested(QStringLiteral("ID скопирован"),
                                   QStringLiteral("Ваш уникальный идентификатор %1 скопирован в буфер обмена.").arg(id),
                                   false);
    }
}

void AppController::startNetworkServices() {
    if (!m_vault.isUnlocked())
        return;
    m_localIp = WinDrop::Net::Server::getLocalIpAddress();
    m_server->start(8000);
    m_discovery->stop();
    m_discovery->start(m_deviceAlias, m_localIp, m_server->getPort(), m_vault.identity().deviceId,
                       m_vault.identity().publicKeyBlob, m_vault.identity().privateKeyBlob);
    emit networkStatusChanged();
}

void AppController::stopNetworkServices() {
    if (m_discovery)
        m_discovery->stop();
    if (m_server)
        m_server->stop();
    emit networkStatusChanged();
}

void AppController::persistFriendsToVault() {
    if (!m_vault.isUnlocked())
        return;
    if (m_saveHistory) {
        m_vault.setChatHistory(m_chatHistory);
    }
    m_vault.setPendingDeliveries(m_pendingDeliveries);
    m_vault.setFriends(
        m_chatModel->exportSavedChats(m_saveHistory ? m_chatHistory : QHash<QString, std::vector<MessageItem>>{}));
}

// ======================== Settings & Device ========================

void AppController::setDeviceAlias(const QString &alias) {
    const QString trimmed = alias.trimmed();
    if (trimmed.isEmpty() || trimmed == m_deviceAlias)
        return;
    m_deviceAlias = trimmed;
    if (m_vault.isUnlocked()) {
        m_vault.setDisplayName(trimmed);
        emit profilesChanged();
    }
    emit deviceAliasChanged();

    if (m_vault.isUnlocked() && m_discovery && m_server) {
        m_discovery->stop();
        m_discovery->start(m_deviceAlias, m_localIp, m_server->getPort(), m_vault.identity().deviceId,
                           m_vault.identity().publicKeyBlob, m_vault.identity().privateKeyBlob);
        emit networkStatusChanged();
    }
}

int AppController::serverPort() const {
    return m_server ? m_server->getPort() : 8000;
}

bool AppController::serverRunning() const {
    return m_server && m_server->isRunning();
}

void AppController::setDownloadFolder(const QString &path) {
#ifdef Q_OS_ANDROID
    // На Android все принятые файлы и каталоги экспортируются через MediaStore в Download/WinDrop,
    // а C++ сервер всегда принимает поток во внутренний кэш (QFile не умеет писать по content:// URI).
    Q_UNUSED(path);
    return;
#else
    if (path.isEmpty())
        return;
    const QString nativePath = QDir::toNativeSeparators(path);
    if (nativePath == m_downloadFolder)
        return;
    m_downloadFolder = nativePath;
    if (m_server) {
        m_server->setDownloadFolder(path);
    }
    emit downloadFolderChanged();
#endif
}

void AppController::setDownloadFolderFromUrl(const QUrl &folderUrl) {
#ifdef Q_OS_ANDROID
    Q_UNUSED(folderUrl);
    return;
#else
    const QString localPath = folderUrl.isLocalFile() ? folderUrl.toLocalFile() : folderUrl.toString();
    if (!localPath.isEmpty()) {
        setDownloadFolder(localPath);
    }
#endif
}

void AppController::openDownloadFolder() {
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<jboolean>("org/windrop/app/WinDropActivity", "openPublicDownloadsFolder", "()Z");
#else
    if (!m_downloadFolder.isEmpty()) {
        QDir().mkpath(m_downloadFolder);
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_downloadFolder));
    }
#endif
}

void AppController::requestAndroidStorageAccess() {
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<jboolean>("org/windrop/app/WinDropActivity", "requestAllFilesAccess", "()Z");
#endif
}

void AppController::handleNativeStorageAccessChanged(bool granted, const QString &publicDir) {
    AppController *inst = g_appControllerInstance.load();
    if (!inst)
        return;
    QMetaObject::invokeMethod(
        inst,
        [inst, granted, publicDir]() {
            const bool changed = (inst->m_androidStorageGranted != granted);
            inst->m_androidStorageGranted = granted;
            if (granted && !publicDir.isEmpty() && inst->m_server) {
                inst->m_server->setDownloadFolder(publicDir);
            }
            const QString label =
                granted ? QStringLiteral("Download / WinDrop") : QStringLiteral("Download / WinDrop (нужен доступ)");
            if (inst->m_downloadFolder != label) {
                inst->m_downloadFolder = label;
                emit inst->downloadFolderChanged();
            }
            if (changed) {
                emit inst->androidStorageStatusChanged();
            }
        },
        Qt::QueuedConnection);
}

void AppController::setQuickSaveMode(int mode) {
    if (mode < 0 || mode > 2 || mode == m_quickSaveMode)
        return;
    m_quickSaveMode = mode;
    if (m_server) {
        m_server->setQuickSave(m_quickSaveMode == 2);
    }
    emit quickSaveChanged();
}

void AppController::setQuickSave(bool enabled) {
    setQuickSaveMode(enabled ? 2 : 0);
}

void AppController::setQuickSaveFriends(bool enabled) {
    if (m_quickSaveFriends == enabled)
        return;
    m_quickSaveFriends = enabled;
    emit quickSaveChanged();
}

void AppController::setAnimationsEnabled(bool enabled) {
    if (m_animationsEnabled == enabled)
        return;
    m_animationsEnabled = enabled;
    emit animationsEnabledChanged();
}

void AppController::setSaveHistory(bool enabled) {
    if (m_saveHistory == enabled)
        return;
    m_saveHistory = enabled;
    emit saveHistoryChanged();
    if (!m_saveHistory && m_vault.isUnlocked()) {
        m_vault.setChatHistory({});
    } else if (m_saveHistory && m_vault.isUnlocked()) {
        persistFriendsToVault();
    }
}

QString AppController::selectionName() const {
    return m_selectedPayload.empty() ? QString() : m_selectedPayload.front().name;
}

QString AppController::selectionSize() const {
    return m_selectedPayload.empty() ? QString() : m_selectedPayload.front().sizeStr;
}

QString AppController::selectionIcon() const {
    if (m_selectedPayload.empty()) {
        return QStringLiteral("qrc:/resources/icons/file.svg");
    }

    const auto &first = m_selectedPayload.front();
    const QString pName = first.name.toLower();

    if (first.type == PayloadType::Folder) {
        return QStringLiteral("qrc:/resources/icons/folder.svg");
    }
    if (first.type == PayloadType::Text || first.type == PayloadType::Clipboard) {
        return QStringLiteral("qrc:/resources/icons/text.svg");
    }
    if (first.type == PayloadType::Media || pName.endsWith(".png") || pName.endsWith(".jpg") ||
        pName.endsWith(".jpeg") || pName.endsWith(".gif") || pName.endsWith(".webp") || pName.endsWith(".svg") ||
        pName.endsWith(".mp4") || pName.endsWith(".mkv") || pName.endsWith(".avi") || pName.endsWith(".mov") ||
        pName.endsWith(".webm") || pName.endsWith(".mp3") || pName.endsWith(".wav") || pName.endsWith(".flac") ||
        pName.endsWith(".ogg") || pName.endsWith(".aac")) {
        return QStringLiteral("qrc:/resources/icons/image.svg");
    }
    if (pName.endsWith(".zip") || pName.endsWith(".rar") || pName.endsWith(".7z") || pName.endsWith(".tar") ||
        pName.endsWith(".gz") || pName.endsWith(".iso")) {
        return QStringLiteral("qrc:/resources/icons/folder.svg");
    }
    return QStringLiteral("qrc:/resources/icons/file.svg");
}

// ======================== Active Chat Getters ========================

QString AppController::activeChatTitle() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat ? chat->title : QStringLiteral("Общий чат LAN");
}

QString AppController::activeChatSubtitle() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat ? chat->subtitle : QString();
}

QString AppController::activeChatAvatar() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat ? chat->avatarLetter : QStringLiteral("LAN");
}

bool AppController::activeChatOnline() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat ? chat->isOnline : false;
}

bool AppController::activeChatIsBroadcast() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat ? chat->isBroadcast : true;
}

bool AppController::activeChatIsGroup() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat ? chat->isGroup : false;
}

bool AppController::activeChatIsFriend() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat ? chat->isFriend : false;
}

bool AppController::activeChatVerified() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat ? chat->isVerified : false;
}

QString AppController::activeChatDeviceId() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat ? chat->peerDeviceId : QString();
}

bool AppController::activeChatHasPublicKey() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    return chat && !chat->publicKey.isEmpty() && m_vault.isUnlocked();
}

QString AppController::activeChatSafetyCode() const {
    const auto *chat = m_chatModel->findById(m_activeChatId);
    if (!chat || chat->publicKey.isEmpty() || !m_vault.isUnlocked()) {
        return QStringLiteral("--- ---");
    }
    return WinDrop::Security::CryptoEngine::computeSafetyCode(m_vault.identity().publicKeyBlob, chat->publicKey);
}

// ======================== File & Transfer Actions ========================

void AppController::selectLocalFiles(const QList<QUrl> &urls) {
    if (urls.isEmpty())
        return;

    m_selectedPayload.clear();
    m_selectedFilePath.clear();

    for (const QUrl &url : urls) {
        const QString localPath = url.isLocalFile() ? url.toLocalFile() : url.toString();
        if (localPath.isEmpty())
            continue;

        m_selectedFilePath = localPath;
        QFileInfo fi(localPath);
        PayloadType type = fi.isDir() ? PayloadType::Folder : PayloadType::File;
        QString sizeStr = fi.isDir() ? QStringLiteral("Папка") : formatSize(static_cast<uint64_t>(fi.size()));

        m_selectedPayload.push_back(
            {QStringLiteral("file_%1").arg(m_selectedPayload.size()), fi.fileName(), sizeStr, type, QString()});
    }

    if (!m_selectedPayload.empty()) {
        emit selectionChanged();
        emit switchTabRequested(1);
    }
}

void AppController::selectLocalFolder(const QUrl &folderUrl) {
    const QString localPath = folderUrl.isLocalFile() ? folderUrl.toLocalFile() : folderUrl.toString();
    if (localPath.isEmpty())
        return;

    QFileInfo fi(localPath);
    m_selectedFilePath = localPath;
    m_selectedPayload.clear();
    m_selectedPayload.push_back(
        {QStringLiteral("id_dir"), fi.fileName(), QStringLiteral("Папка"), PayloadType::Folder, QString()});
    emit selectionChanged();
}

void AppController::selectTextMessage(const QString &text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return;

    m_selectedFilePath.clear();
    m_selectedPayload.clear();
    m_selectedPayload.push_back({QStringLiteral("id_text"), QStringLiteral("Текстовое сообщение"),
                                 QStringLiteral("%1 байт").arg(trimmed.toUtf8().size()), PayloadType::Text, trimmed});
    emit selectionChanged();
}

void AppController::selectFromClipboard() {
    const QClipboard *clipboard = QGuiApplication::clipboard();
    const QString text = clipboard ? clipboard->text() : QString();
    if (!text.isEmpty()) {
        m_selectedFilePath.clear();
        m_selectedPayload.clear();
        m_selectedPayload.push_back({QStringLiteral("id_clip"), QStringLiteral("Буфер обмена"),
                                     QStringLiteral("%1 байт").arg(text.toUtf8().size()), PayloadType::Clipboard,
                                     text});
        emit selectionChanged();
    } else {
        emit notificationRequested(QStringLiteral("Буфер обмена"), QStringLiteral("Буфер обмена пуст."), false);
    }
}

void AppController::handleDroppedText(const QString &text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return;
    selectTextMessage(trimmed);
    emit switchTabRequested(1);
}

void AppController::clearSelection() {
    m_selectedFilePath.clear();
    m_selectedPayload.clear();
    emit selectionChanged();
}

void AppController::sendToDevice(const QString &deviceId) {
    const DeviceItem *dev = m_deviceModel->findById(deviceId);
    if (!dev)
        return;

    if (m_selectedPayload.empty()) {
        emit notificationRequested(
            QStringLiteral("WinDrop"),
            QStringLiteral("Сначала выберите файл или текст, затем нажмите «Отправить» на карточке %1.")
                .arg(dev->alias),
            false);
        return;
    }

    int targetPort = 8000;
    if (dev->id.contains(':')) {
        bool ok = false;
        int p = dev->id.section(':', -1).toInt(&ok);
        if (ok && p > 0)
            targetPort = p;
    }

    const auto &first = m_selectedPayload.front();
    if (first.type == PayloadType::Text || first.type == PayloadType::Clipboard) {
        m_client->sendMessageAsync(dev->ip, targetPort, m_deviceAlias, dev->alias, first.preview,
                                   WinDrop::Net::TargetMode::Direct, myDeviceId());
        emit notificationRequested(QStringLiteral("Отправлено"),
                                   QStringLiteral("Текстовое сообщение отправлено на %1.").arg(dev->alias), false);
        return;
    }

    if (m_selectedFilePath.isEmpty()) {
        emit notificationRequested(
            QStringLiteral("WinDrop"),
            QStringLiteral("Сначала выберите файл через кнопку «Файл», затем нажмите «Отправить» на карточке %1.")
                .arg(dev->alias),
            false);
        return;
    }

    startTransferUi(QStringLiteral("Передача на %1").arg(dev->alias), first.name, first.sizeStr);

    if (QFileInfo(m_selectedFilePath).isDir()) {
        m_client->sendFolderAsync(dev->ip, targetPort, m_selectedFilePath, m_deviceAlias, dev->alias,
                                  WinDrop::Net::TargetMode::Direct, myDeviceId());
    } else {
        m_client->sendFileAsync(dev->ip, targetPort, m_selectedFilePath, m_deviceAlias, dev->alias,
                                WinDrop::Net::TargetMode::Direct, myDeviceId());
    }
}

void AppController::addManualDevice(const QString &ipInput) {
    QString cleanIp = ipInput.trimmed();
    if (cleanIp.isEmpty())
        return;

    int port = 8000;
    if (cleanIp.contains(':')) {
        bool ok = false;
        int parsedPort = cleanIp.section(':', -1).toInt(&ok);
        if (ok && parsedPort > 0)
            port = parsedPort;
        cleanIp = cleanIp.section(':', 0, 0);
    }

    DeviceItem item;
    item.id = QStringLiteral("%1:%2").arg(cleanIp).arg(port);
    item.alias = QStringLiteral("Компьютер %1").arg(cleanIp);
    item.ip = cleanIp;
    item.deviceType = QStringLiteral("Прямой ввод • порт %1").arg(port);
    item.icon = QStringLiteral("PC");
    item.isOnline = true;
    item.isSelected = false;

    m_deviceModel->addManualDevice(item);
}

void AppController::refreshDevices() {
    if (m_discovery) {
        m_discovery->sendBeaconNow();
    }
}

void AppController::cancelTransfer() {
    m_transferActive = false;
    m_transferFinished = false;
    m_transferProgress = 0;
    emit transferStateChanged();
}

void AppController::restartServer() {
    if (!m_vault.isUnlocked())
        return;
    stopNetworkServices();
    startNetworkServices();
}

void AppController::stopServer() {
    if (!m_server)
        return;
    m_server->stop();
    emit networkStatusChanged();
}

void AppController::respondIncomingTransfer(bool accepted) {
    QString nextFile, nextSize, nextSender;
    bool hasNext = false;
    {
        std::lock_guard<std::mutex> lock(m_confirmMutex);
        if (!m_confirmQueue.empty()) {
            auto front = m_confirmQueue.front();
            m_confirmQueue.pop_front();
            front->accepted = accepted;
            front->decided = true;
        }
        if (!m_confirmQueue.empty()) {
            hasNext = true;
            const auto &next = m_confirmQueue.front();
            nextFile = next->fileName;
            nextSize = next->sizeStr;
            nextSender = (m_confirmQueue.size() > 1)
                             ? QStringLiteral("%1 (+%2 в очереди)").arg(next->sender).arg(m_confirmQueue.size() - 1)
                             : next->sender;
        }
    }
    m_confirmCv.notify_all();

    if (hasNext) {
        m_incomingFileName = nextFile;
        m_incomingFileSize = nextSize;
        m_incomingSender = nextSender;
        m_incomingPromptVisible = true;
    } else {
        m_incomingPromptVisible = false;
    }
    emit incomingPromptChanged();
}

// ======================== Chat / Messenger ========================

void AppController::setCurrentTabIndex(int index) {
    m_currentTabIndex = index;
    if (m_currentTabIndex == 0 && !m_activeChatId.isEmpty()) {
        m_chatModel->clearUnread(m_activeChatId);
    }
}

void AppController::selectChat(const QString &chatId) {
    if (chatId.isEmpty())
        return;
    m_activeChatId = chatId;
    m_chatModel->clearUnread(chatId);
    m_messageModel->setMessages(m_chatHistory.value(chatId));
    emit activeChatChanged();
}

void AppController::setChatFilter(const QString &filter) {
    m_chatModel->setFilterText(filter);
}

void AppController::sendChatMessage(const QString &text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return;

    const auto *chat = m_chatModel->findById(m_activeChatId);
    if (!chat)
        return;

    const QString msgId = QStringLiteral("out_%1").arg(QDateTime::currentMSecsSinceEpoch());
    bool deliveredNow = true;

    if (chat->isBroadcast) {
        for (const auto &dev : m_discoveredDevices) {
            int port = 8000;
            if (dev.id.contains(':')) {
                bool ok = false;
                int p = dev.id.section(':', -1).toInt(&ok);
                if (ok && p > 0)
                    port = p;
            }
            m_client->sendMessageAsync(dev.ip, port, m_deviceAlias, QStringLiteral("ALL"), trimmed,
                                       WinDrop::Net::TargetMode::Broadcast, myDeviceId());
        }
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("MESSAGE"), QStringLiteral("SUCCESS"), QStringLiteral("broadcast"),
            QStringLiteral("Отправлено сообщение всем в LAN (%1 узлов, %2 байт)")
                .arg(m_discoveredDevices.size())
                .arg(trimmed.toUtf8().size()));
    } else if (chat->isGroup) {
        int sentOnline = 0;
        int queuedOffline = 0;
        const QString groupPayload = QStringLiteral("[%1] %2").arg(chat->title, trimmed);
        for (const QString &memberId : chat->memberIds) {
            const auto *m = m_chatModel->findById(memberId);
            if (!m)
                continue;
            if (m->isOnline && !m->ip.isEmpty()) {
                m_client->sendMessageAsync(m->ip, m->port, m_deviceAlias, m->title, groupPayload,
                                           WinDrop::Net::TargetMode::Group, myDeviceId());
                ++sentOnline;
            } else {
                m_pendingDeliveries.push_back({memberId, msgId, false, groupPayload, true});
                ++queuedOffline;
            }
        }
        deliveredNow = (queuedOffline == 0 && sentOnline > 0);
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("MESSAGE"), QStringLiteral("SUCCESS"), chat->title,
            QStringLiteral("Групповое сообщение [Group]: отправлено %1 онлайн, в очереди %2 оффлайн")
                .arg(sentOnline)
                .arg(queuedOffline));
    } else {
        if (chat->isOnline && !chat->ip.isEmpty()) {
            m_client->sendMessageAsync(chat->ip, chat->port, m_deviceAlias, chat->title, trimmed,
                                       WinDrop::Net::TargetMode::Direct, myDeviceId());
            WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("MESSAGE"), QStringLiteral("SUCCESS"), chat->ip,
                                                        QStringLiteral("Отправлено сообщение для %1 [Direct, %2 байт]")
                                                            .arg(chat->title)
                                                            .arg(trimmed.toUtf8().size()));
        } else {
            // Собеседник оффлайн — ставим в отложенную очередь доставки
            deliveredNow = false;
            m_pendingDeliveries.push_back({chat->id, msgId, false, trimmed, false});
            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("MESSAGE"), QStringLiteral("INFO"), chat->ip.isEmpty() ? chat->peerDeviceId : chat->ip,
                QStringLiteral("Сообщение для %1 поставлено в очередь (ожидание выхода в сеть)").arg(chat->title));
        }
    }

    MessageItem msg;
    msg.id = msgId;
    msg.senderName = m_deviceAlias;
    msg.senderId = m_localIp;
    msg.isOutgoing = true;
    msg.type = MessageType::Text;
    msg.content = trimmed;
    msg.time = QTime::currentTime().toString(QStringLiteral("HH:mm"));
    msg.isDelivered = deliveredNow;

    recordChatMessage(m_activeChatId, msg, false);
}

void AppController::sendChatMessageWithReply(const QString &text, const QString &replySender,
                                             const QString &replySnippet) {
    const QString cleanText = text.trimmed();
    if (cleanText.isEmpty())
        return;

    const QString cleanSnippet = replySnippet.simplified().left(90);
    if (cleanSnippet.isEmpty()) {
        sendChatMessage(cleanText);
        return;
    }

    const QString author = replySender.trimmed().isEmpty() ? QStringLiteral("Сообщение") : replySender.trimmed();
    const QString formatted = QStringLiteral("↩ %1: %2\n%3").arg(author, cleanSnippet, cleanText);
    sendChatMessage(formatted);
}

bool AppController::isImagePath(const QString &filePath, const QString &fileName) const {
    const QString target = !fileName.isEmpty() ? fileName : filePath;
    if (target.isEmpty() || target.startsWith(QStringLiteral("📁")))
        return false;
    const QString ext = QFileInfo(target).suffix().toLower();
    const bool extOk = (ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg") || ext == QStringLiteral("png") ||
                        ext == QStringLiteral("webp") || ext == QStringLiteral("gif") || ext == QStringLiteral("bmp"));
    if (!extOk)
        return false;
    if (filePath.isEmpty())
        return false;
    if (filePath.startsWith(QStringLiteral("content://")))
        return true;
    const QString localPath = filePath.startsWith(QStringLiteral("file://")) ? QUrl(filePath).toLocalFile() : filePath;
    const QFileInfo fi(localPath);
    return fi.exists() && fi.isFile() && fi.size() > 0;
}

QUrl AppController::imagePreviewUrl(const QString &filePath) const {
    if (filePath.isEmpty())
        return {};
    if (filePath.startsWith(QStringLiteral("content://"))) {
        return QUrl(filePath);
    }
    const QString localPath = filePath.startsWith(QStringLiteral("file://")) ? QUrl(filePath).toLocalFile() : filePath;
    if (QFileInfo::exists(localPath)) {
        return QUrl(QStringLiteral("image://preview/") + QString::fromLatin1(localPath.toUtf8().toPercentEncoding()));
    }
    return {};
}

QVariantMap AppController::albumPreviewInfo(const QString &filePath) const {
    if (filePath.isEmpty()) {
        return {};
    }
    const auto cachedIt = m_albumCache.constFind(filePath);
    if (cachedIt != m_albumCache.constEnd()) {
        return cachedIt.value();
    }

    QVariantMap res;
    QStringList previewPaths;
    QStringList previewNames;
    int totalImages = 0;

    auto isImgExt = [](const QString &name) {
        const QString ext = QFileInfo(name).suffix().toLower();
        return ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg") || ext == QStringLiteral("png") ||
               ext == QStringLiteral("webp") || ext == QStringLiteral("gif") || ext == QStringLiteral("bmp");
    };

    if (filePath.startsWith(QStringLiteral("bundle::"))) {
        const QStringList items = filePath.mid(8).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &p : items) {
            const QFileInfo fi(p);
            if (fi.exists() && fi.isFile() && fi.size() > 0 && isImgExt(fi.fileName())) {
                ++totalImages;
                if (previewPaths.size() < 4) {
                    previewPaths.push_back(fi.absoluteFilePath());
                    previewNames.push_back(fi.fileName());
                }
            }
        }
    } else if (!filePath.isEmpty()) {
        const QFileInfo rootFi(filePath);
        if (rootFi.exists() && rootFi.isDir()) {
            QDir dir(rootFi.absoluteFilePath());
            const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
            for (const QFileInfo &fi : entries) {
                if (fi.size() > 0 && isImgExt(fi.fileName())) {
                    ++totalImages;
                    if (previewPaths.size() < 4) {
                        previewPaths.push_back(fi.absoluteFilePath());
                        previewNames.push_back(fi.fileName());
                    }
                }
            }
        }
    }

    res.insert(QStringLiteral("count"), totalImages);
    res.insert(QStringLiteral("paths"), previewPaths);
    res.insert(QStringLiteral("names"), previewNames);
    if (m_albumCache.size() > 256) {
        m_albumCache.clear();
    }
    m_albumCache.insert(filePath, res);
    return res;
}

bool AppController::pasteImageFromClipboard() {
    const QClipboard *cb = QGuiApplication::clipboard();
    if (!cb)
        return false;

    const QImage img = cb->image();
    if (img.isNull())
        return false;

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/clipboard");
    QDir().mkpath(dir);
    const QString fileName =
        QStringLiteral("Screenshot_%1.png").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH-mm-ss")));
    const QString outPath = QDir(dir).filePath(fileName);
    if (!img.save(outPath, "PNG")) {
        return false;
    }

    sendChatFile(QUrl::fromLocalFile(outPath));
    return true;
}

void AppController::sendClipboardNow() {
    if (pasteImageFromClipboard()) {
        return;
    }
    const QClipboard *cb = QGuiApplication::clipboard();
    const QString text = cb ? cb->text().trimmed() : QString();
    if (!text.isEmpty()) {
        sendChatMessage(text);
    } else {
        emit notificationRequested(QStringLiteral("Буфер обмена"),
                                   QStringLiteral("В буфере обмена сейчас нет текста или изображения."), false);
    }
}

void AppController::copyTextToClipboard(const QString &text) {
    if (text.isEmpty())
        return;
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(text);
    }
}

void AppController::openExternalLink(const QString &url) {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty())
        return;
    QDesktopServices::openUrl(QUrl::fromUserInput(trimmed));
}

void AppController::clearActiveChatHistory() {
    if (m_activeChatId.isEmpty())
        return;
    m_chatHistory.remove(m_activeChatId);
    m_messageModel->clear();
    m_chatModel->updateLastMessage(m_activeChatId, QStringLiteral("История очищена"), QString(), false);
    persistFriendsToVault();
    emit activeChatChanged();
}

void AppController::deleteMessages(const QStringList &messageIds) {
    if (m_activeChatId.isEmpty() || messageIds.isEmpty())
        return;

    QSet<QString> idSet;
    idSet.reserve(messageIds.size());
    for (const QString &id : messageIds) {
        if (!id.isEmpty())
            idSet.insert(id);
    }
    if (idSet.isEmpty())
        return;

    auto &history = m_chatHistory[m_activeChatId];
    const auto oldSize = history.size();
    history.erase(
        std::remove_if(history.begin(), history.end(), [&](const MessageItem &m) { return idSet.contains(m.id); }),
        history.end());

    if (history.size() == oldSize)
        return;

    m_messageModel->removeMessages(idSet);

    if (history.empty()) {
        m_chatModel->updateLastMessage(m_activeChatId, QStringLiteral("Нет сообщений"), QString(), false);
    } else {
        const auto &last = history.back();
        const QString preview =
            (last.type == MessageType::File) ? QStringLiteral("📎 %1").arg(last.content) : last.content;
        m_chatModel->updateLastMessage(m_activeChatId, preview, last.time, false);
    }

    persistFriendsToVault();
}

void AppController::copyMessagesByIds(const QStringList &messageIds) {
    if (m_activeChatId.isEmpty() || messageIds.isEmpty())
        return;

    QSet<QString> idSet(messageIds.begin(), messageIds.end());
    const auto &history = m_chatHistory.value(m_activeChatId);
    QStringList lines;
    for (const auto &m : history) {
        if (idSet.contains(m.id) && !m.content.isEmpty()) {
            lines.push_back(m.content);
        }
    }
    if (!lines.isEmpty()) {
        copyTextToClipboard(lines.join(QStringLiteral("\n")));
    }
}

void AppController::requestQuitApp() {
    emit quitRequested();
}

QString AppController::pendingShareSummary() const {
    if (!m_pendingSharePaths.isEmpty()) {
        if (m_pendingSharePaths.size() == 1) {
            return QStringLiteral("Файл: %1").arg(QFileInfo(m_pendingSharePaths.first()).fileName());
        }
        return QStringLiteral("Выбрано файлов: %1 (уйдут каталогом)").arg(m_pendingSharePaths.size());
    }
    if (!m_pendingShareText.isEmpty()) {
        return QStringLiteral("Текст: %1").arg(m_pendingShareText.simplified().left(48));
    }
    return {};
}

void AppController::sendPendingShareToActiveChat() {
    if (!hasPendingShare())
        return;
    const QStringList paths = m_pendingSharePaths;
    const QString text = m_pendingShareText;
    m_pendingSharePaths.clear();
    m_pendingShareText.clear();
    emit pendingShareChanged();

    if (!paths.isEmpty()) {
        QList<QUrl> urls;
        for (const QString &p : paths) {
            urls.push_back(QUrl::fromLocalFile(p));
        }
        sendChatFiles(urls);
    }
    if (!text.trimmed().isEmpty()) {
        sendChatMessage(text);
    }
}

void AppController::discardPendingShare() {
    if (!hasPendingShare())
        return;
    m_pendingSharePaths.clear();
    m_pendingShareText.clear();
    emit pendingShareChanged();
}

void AppController::handleNativeAndroidShare(const QStringList &filePaths, const QString &sharedText) {
    AppController *inst = g_appControllerInstance.load();
    if (!inst)
        return;
    QMetaObject::invokeMethod(
        inst,
        [inst, filePaths, sharedText]() {
            inst->m_pendingSharePaths = filePaths;
            inst->m_pendingShareText = sharedText;
            emit inst->pendingShareChanged();
        },
        Qt::QueuedConnection);
}

void AppController::sendChatFile(const QUrl &fileUrl) {
    QString localPath = fileUrl.isLocalFile() ? fileUrl.toLocalFile() : fileUrl.toString();
    if (localPath.isEmpty())
        return;

#ifdef Q_OS_ANDROID
    if (localPath.startsWith(QStringLiteral("content://"))) {
        QJniObject jUri = QJniObject::fromString(localPath);
        QJniObject jCopied =
            QJniObject::callStaticObjectMethod("org/windrop/app/WinDropActivity", "copyContentUriToOutgoing",
                                               "(Ljava/lang/String;)Ljava/lang/String;", jUri.object<jstring>());
        if (jCopied.isValid()) {
            const QString copiedPath = jCopied.toString();
            if (!copiedPath.isEmpty()) {
                localPath = copiedPath;
            }
        }
    }
#endif

    QFileInfo fi(localPath);
    if (!fi.exists())
        return;
    if (fi.isDir()) {
        sendChatFolder(QUrl::fromLocalFile(localPath));
        return;
    }

    const auto *chat = m_chatModel->findById(m_activeChatId);
    if (!chat)
        return;

    const QString sizeStr = formatSize(static_cast<uint64_t>(fi.size()));
    const QString msgId = QStringLiteral("file_%1").arg(QDateTime::currentMSecsSinceEpoch());
    bool deliveredNow = false;

    if (chat->isBroadcast) {
        if (m_discoveredDevices.empty()) {
            emit notificationRequested(QStringLiteral("Отправка файла"),
                                       QStringLiteral("В локальной сети пока нет других онлайн-устройств."), false);
            return;
        }
        for (const auto &dev : m_discoveredDevices) {
            int port = 8000;
            if (dev.id.contains(':')) {
                bool ok = false;
                int p = dev.id.section(':', -1).toInt(&ok);
                if (ok && p > 0)
                    port = p;
            }
            enqueueFileJob(
                {dev.ip, port, localPath, dev.alias, WinDrop::Net::TargetMode::Broadcast, m_activeChatId, msgId});
        }
    } else if (chat->isGroup) {
        int queuedOnline = 0;
        int queuedOffline = 0;
        for (const QString &memberId : chat->memberIds) {
            const auto *m = m_chatModel->findById(memberId);
            if (!m)
                continue;
            if (m->isOnline && !m->ip.isEmpty()) {
                enqueueFileJob(
                    {m->ip, m->port, localPath, m->title, WinDrop::Net::TargetMode::Group, m_activeChatId, msgId});
                ++queuedOnline;
            } else {
                m_pendingDeliveries.push_back({memberId, msgId, true, localPath, true});
                ++queuedOffline;
            }
        }
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("TRANSFER"), QStringLiteral("INFO"), chat->title,
            QStringLiteral("Групповая отправка файла «%1» (%2): %3 онлайн, %4 в очереди оффлайн")
                .arg(fi.fileName(), sizeStr)
                .arg(queuedOnline)
                .arg(queuedOffline));
    } else {
        if (chat->isOnline && !chat->ip.isEmpty()) {
            enqueueFileJob({chat->ip, chat->port, localPath, chat->title, WinDrop::Net::TargetMode::Direct,
                            m_activeChatId, msgId});
        } else {
            m_pendingDeliveries.push_back({chat->id, msgId, true, localPath, false});
            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("INFO"), chat->ip.isEmpty() ? chat->peerDeviceId : chat->ip,
                QStringLiteral("Файл «%1» для %2 поставлен в очередь отложенной доставки")
                    .arg(fi.fileName(), chat->title));
        }
    }

    MessageItem msg;
    msg.id = msgId;
    msg.senderName = m_deviceAlias;
    msg.senderId = m_localIp;
    msg.isOutgoing = true;
    msg.type = MessageType::File;
    msg.content = fi.fileName();
    msg.extraInfo = sizeStr;
    msg.filePath = localPath;
    msg.time = QTime::currentTime().toString(QStringLiteral("HH:mm"));
    msg.isDelivered = deliveredNow;

    recordChatMessage(m_activeChatId, msg, false);
}

void AppController::sendChatFiles(const QList<QUrl> &urls) {
    if (urls.isEmpty())
        return;
    if (urls.size() == 1) {
        sendChatFile(urls.first());
        return;
    }

    // При выборе 2 и более файлов автоматически объединяем их в единый каталог (пакет) с проверкой SHA-256!
    const auto *chat = m_chatModel->findById(m_activeChatId);
    if (!chat)
        return;

    QStringList resolvedPaths;
    uint64_t totalSize = 0;

    for (const QUrl &u : urls) {
        QString localPath = u.isLocalFile() ? u.toLocalFile() : u.toString();
        if (localPath.isEmpty())
            continue;

#ifdef Q_OS_ANDROID
        if (localPath.startsWith(QStringLiteral("content://"))) {
            QJniObject jUri = QJniObject::fromString(localPath);
            QJniObject jCopied =
                QJniObject::callStaticObjectMethod("org/windrop/app/WinDropActivity", "copyContentUriToOutgoing",
                                                   "(Ljava/lang/String;)Ljava/lang/String;", jUri.object<jstring>());
            if (jCopied.isValid() && !jCopied.toString().isEmpty()) {
                localPath = jCopied.toString();
            }
        }
#endif
        QFileInfo fi(localPath);
        if (!fi.exists())
            continue;
        resolvedPaths.push_back(fi.absoluteFilePath());
        if (fi.isFile()) {
            totalSize += static_cast<uint64_t>(std::max<qint64>(0, fi.size()));
        }
    }

    if (resolvedPaths.isEmpty())
        return;
    if (resolvedPaths.size() == 1) {
        sendChatFile(QUrl::fromLocalFile(resolvedPaths.first()));
        return;
    }

    const QString bundleName =
        QStringLiteral("Подборка_%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH-mm-ss")));
    const QString msgId = QStringLiteral("bundle_%1").arg(QDateTime::currentMSecsSinceEpoch());

    if (chat->isBroadcast) {
        if (m_discoveredDevices.empty()) {
            emit notificationRequested(QStringLiteral("Отправка каталога"),
                                       QStringLiteral("В локальной сети пока нет других онлайн-устройств."), false);
            return;
        }
        for (const auto &dev : m_discoveredDevices) {
            int port = 8000;
            if (dev.id.contains(':')) {
                bool ok = false;
                int p = dev.id.section(':', -1).toInt(&ok);
                if (ok && p > 0)
                    port = p;
            }
            enqueueFileJob({dev.ip, port, QString(), dev.alias, WinDrop::Net::TargetMode::Broadcast, m_activeChatId,
                            msgId, true, bundleName, resolvedPaths});
        }
    } else if (chat->isGroup) {
        int queuedOnline = 0;
        for (const QString &memberId : chat->memberIds) {
            const auto *m = m_chatModel->findById(memberId);
            if (!m)
                continue;
            if (m->isOnline && !m->ip.isEmpty()) {
                enqueueFileJob({m->ip, m->port, QString(), m->title, WinDrop::Net::TargetMode::Group, m_activeChatId,
                                msgId, true, bundleName, resolvedPaths});
                ++queuedOnline;
            }
        }
        if (queuedOnline == 0) {
            emit notificationRequested(QStringLiteral("Отправка подборки"),
                                       QStringLiteral("В группе сейчас нет участников в сети."), false);
            return;
        }
    } else {
        if (chat->isOnline && !chat->ip.isEmpty()) {
            enqueueFileJob({chat->ip, chat->port, QString(), chat->title, WinDrop::Net::TargetMode::Direct,
                            m_activeChatId, msgId, true, bundleName, resolvedPaths});
        } else {
            // Если собеседник оффлайн — ставим файлы в отложенную очередь
            for (const QString &p : resolvedPaths) {
                m_pendingDeliveries.push_back({chat->id, msgId, true, p, false});
            }
        }
    }

    MessageItem msg;
    msg.id = msgId;
    msg.senderName = m_deviceAlias;
    msg.senderId = myDeviceId();
    msg.isOutgoing = true;
    msg.type = MessageType::File;
    msg.content = QStringLiteral("📁 %1 (%2 файлов)").arg(bundleName).arg(resolvedPaths.size());
    msg.extraInfo = totalSize > 0 ? QStringLiteral("%1 • каталог SHA-256").arg(formatSize(totalSize))
                                  : QStringLiteral("Каталог • SHA-256");
    msg.filePath = QStringLiteral("bundle::") + resolvedPaths.join(QLatin1Char('\n'));
    msg.time = QTime::currentTime().toString(QStringLiteral("HH:mm"));
    msg.isDelivered = false;

    recordChatMessage(m_activeChatId, msg, false);
}

void AppController::sendChatFolder(const QUrl &folderUrl) {
    QString localPath = folderUrl.isLocalFile() ? folderUrl.toLocalFile() : folderUrl.toString();
    if (localPath.isEmpty())
        return;

#ifdef Q_OS_ANDROID
    if (localPath.startsWith(QStringLiteral("content://"))) {
        QJniObject jUri = QJniObject::fromString(localPath);
        QJniObject jCopied =
            QJniObject::callStaticObjectMethod("org/windrop/app/WinDropActivity", "copyContentTreeToOutgoing",
                                               "(Ljava/lang/String;)Ljava/lang/String;", jUri.object<jstring>());
        if (jCopied.isValid()) {
            const QString copiedDir = jCopied.toString();
            if (!copiedDir.isEmpty()) {
                localPath = copiedDir;
            }
        }
    }
#endif

    const auto *chat = m_chatModel->findById(m_activeChatId);
    if (!chat)
        return;

    QFileInfo fi(localPath);
    if (!fi.exists() || !fi.isDir()) {
        emit notificationRequested(QStringLiteral("Отправка каталога"),
                                   QStringLiteral("Выбранный каталог недоступен для чтения."), true);
        return;
    }

    QString folderName = QDir(fi.absoluteFilePath()).dirName();
    if (folderName.isEmpty())
        folderName = QStringLiteral("Каталог");

    const QString msgId = QStringLiteral("dir_%1").arg(QDateTime::currentMSecsSinceEpoch());

    if (chat->isBroadcast) {
        if (m_discoveredDevices.empty()) {
            emit notificationRequested(QStringLiteral("Отправка каталога"),
                                       QStringLiteral("В локальной сети пока нет других онлайн-устройств."), false);
            return;
        }
        for (const auto &dev : m_discoveredDevices) {
            int port = 8000;
            if (dev.id.contains(':')) {
                bool ok = false;
                int p = dev.id.section(':', -1).toInt(&ok);
                if (ok && p > 0)
                    port = p;
            }
            enqueueFileJob({dev.ip, port, fi.absoluteFilePath(), dev.alias, WinDrop::Net::TargetMode::Broadcast,
                            m_activeChatId, msgId, true});
        }
    } else if (chat->isGroup) {
        int queuedOnline = 0;
        int queuedOffline = 0;
        for (const QString &memberId : chat->memberIds) {
            const auto *m = m_chatModel->findById(memberId);
            if (!m)
                continue;
            if (m->isOnline && !m->ip.isEmpty()) {
                enqueueFileJob({m->ip, m->port, fi.absoluteFilePath(), m->title, WinDrop::Net::TargetMode::Group,
                                m_activeChatId, msgId, true});
                ++queuedOnline;
            } else {
                m_pendingDeliveries.push_back({memberId, msgId, true, fi.absoluteFilePath(), true});
                ++queuedOffline;
            }
        }
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("TRANSFER"), QStringLiteral("INFO"), chat->title,
            QStringLiteral("Групповая отправка каталога «%1»: %2 онлайн, %3 в очереди оффлайн")
                .arg(folderName)
                .arg(queuedOnline)
                .arg(queuedOffline));
    } else {
        if (chat->isOnline && !chat->ip.isEmpty()) {
            enqueueFileJob({chat->ip, chat->port, fi.absoluteFilePath(), chat->title, WinDrop::Net::TargetMode::Direct,
                            m_activeChatId, msgId, true});
        } else {
            m_pendingDeliveries.push_back({chat->id, msgId, true, fi.absoluteFilePath(), false});
            WinDrop::Audit::AuditLogger::instance().log(
                QStringLiteral("TRANSFER"), QStringLiteral("INFO"), chat->ip.isEmpty() ? chat->peerDeviceId : chat->ip,
                QStringLiteral("Каталог «%1» для %2 поставлен в очередь отложенной доставки")
                    .arg(folderName, chat->title));
        }
    }

    MessageItem msg;
    msg.id = msgId;
    msg.senderName = m_deviceAlias;
    msg.senderId = myDeviceId();
    msg.isOutgoing = true;
    msg.type = MessageType::File;
    msg.content = QStringLiteral("📁 %1").arg(folderName);
    msg.extraInfo = QStringLiteral("Каталог • потоковая передача SHA-256");
    msg.filePath = fi.absoluteFilePath();
    msg.time = QTime::currentTime().toString(QStringLiteral("HH:mm"));
    msg.isDelivered = false;

    recordChatMessage(m_activeChatId, msg, false);
}

void AppController::openChatFile(const QString &filePath, const QString &fileName) {
    if (filePath.isEmpty()) {
        emit notificationRequested(
            QStringLiteral("Открытие файла"),
            QStringLiteral("Путь к файлу недоступен (возможно, он был получен в предыдущей версии)."), false);
        return;
    }

    if (filePath.startsWith(QStringLiteral("bundle::"))) {
        const QStringList items = filePath.mid(8).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (!items.isEmpty()) {
            const QString parentDir = QFileInfo(items.first()).absolutePath();
            if (QFileInfo::exists(parentDir)) {
                openChatFile(parentDir, fileName);
                return;
            }
        }
        return;
    }

    const QFileInfo fi(filePath);
    if (fi.exists() && fi.isDir()) {
#ifdef Q_OS_ANDROID
        const QString folderName = QDir(fi.absoluteFilePath()).dirName();
        const QString relSubDir =
            folderName.isEmpty() ? QStringLiteral("WinDrop") : QStringLiteral("WinDrop/%1").arg(folderName);
        QJniObject jSub = QJniObject::fromString(relSubDir);
        const jboolean opened = QJniObject::callStaticMethod<jboolean>(
            "org/windrop/app/WinDropActivity", "openPublicFolder", "(Ljava/lang/String;)Z", jSub.object<jstring>());
        if (opened)
            return;
        QString title = fileName.isEmpty() ? folderName : fileName;
        emit folderViewerRequested(fi.absoluteFilePath(), title);
        return;
#else
        QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath()));
        return;
#endif
    }

#ifdef Q_OS_ANDROID
    QJniObject jUri = QJniObject::fromString(filePath);
    QJniObject jName = QJniObject::fromString(fileName);
    const jboolean ok = QJniObject::callStaticMethod<jboolean>("org/windrop/app/WinDropActivity", "openContentUri",
                                                               "(Ljava/lang/String;Ljava/lang/String;)Z",
                                                               jUri.object<jstring>(), jName.object<jstring>());
    if (ok)
        return;
#endif

    if (fi.exists()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
    } else if (filePath.startsWith(QStringLiteral("content://")) || filePath.startsWith(QStringLiteral("file://"))) {
        QDesktopServices::openUrl(QUrl(filePath));
    } else {
        emit notificationRequested(QStringLiteral("Файл не найден"),
                                   QStringLiteral("Не удалось открыть «%1» — возможно, файл был перемещён или удалён.")
                                       .arg(fileName.isEmpty() ? filePath : fileName),
                                   true);
    }
}

QVariantList AppController::listFolderEntries(const QString &dirPath) const {
    QVariantList out;
    QDir dir(dirPath);
    if (!dir.exists())
        return out;

    const QFileInfoList entries = dir.entryInfoList(QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot,
                                                    QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);

    for (const QFileInfo &e : entries) {
        QVariantMap item;
        item.insert(QStringLiteral("name"), e.fileName());
        item.insert(QStringLiteral("path"), e.absoluteFilePath());
        item.insert(QStringLiteral("isDir"), e.isDir());
        if (e.isDir()) {
            const int subCount =
                QDir(e.absoluteFilePath()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size();
            item.insert(QStringLiteral("sizeText"), QStringLiteral("Папка • %1 эл.").arg(subCount));
        } else {
            item.insert(QStringLiteral("sizeText"), formatSize(static_cast<uint64_t>(std::max<qint64>(0, e.size()))));
        }
        out.push_back(item);
    }
    return out;
}

QString AppController::parentFolderPath(const QString &currentPath, const QString &rootPath) const {
    const QString cleanCurr = QDir::cleanPath(currentPath);
    const QString cleanRoot = QDir::cleanPath(rootPath);
    if (cleanCurr == cleanRoot || cleanCurr.isEmpty())
        return cleanRoot;
    QDir d(cleanCurr);
    if (!d.cdUp())
        return cleanRoot;
    const QString up = QDir::cleanPath(d.absolutePath());
    if (!up.startsWith(cleanRoot))
        return cleanRoot;
    return up;
}

void AppController::exportLocalFileToDownloads(const QString &localPath) {
    QFileInfo fi(localPath);
    if (!fi.exists() || !fi.isFile())
        return;
#ifdef Q_OS_ANDROID
    QJniObject jSrc = QJniObject::fromString(fi.absoluteFilePath());
    QJniObject jName = QJniObject::fromString(fi.fileName());
    QJniObject jUri = QJniObject::callStaticObjectMethod("org/windrop/app/WinDropActivity", "saveToPublicDownloads",
                                                         "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                                                         jSrc.object<jstring>(), jName.object<jstring>());
    const bool ok = jUri.isValid() && !jUri.toString().isEmpty();
    emit notificationRequested(ok ? QStringLiteral("Сохранено в Загрузки") : QStringLiteral("Ошибка сохранения"),
                               ok ? QStringLiteral("Файл «%1» скопирован в «Загрузки/WinDrop».").arg(fi.fileName())
                                  : QStringLiteral("Не удалось скопировать «%1» в папку Загрузки.").arg(fi.fileName()),
                               !ok);
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
#endif
}

void AppController::promoteActiveChatToFriend() {
    if (m_chatModel->promoteToFriend(m_activeChatId)) {
        persistFriendsToVault();
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("AUTH"), QStringLiteral("SUCCESS"), activeChatDeviceId(),
            QStringLiteral("Контакт «%1» добавлен в список друзей").arg(activeChatTitle()));
        emit activeChatChanged();
    }
}

bool AppController::createGroupChat(const QString &name, const QStringList &memberChatIds) {
    if (name.trimmed().isEmpty()) {
        emit notificationRequested(QStringLiteral("Создание группы"), QStringLiteral("Введите название группы."), true);
        return false;
    }
    if (memberChatIds.isEmpty()) {
        emit notificationRequested(QStringLiteral("Создание группы"),
                                   QStringLiteral("Выберите хотя бы одного участника."), true);
        return false;
    }

    const QString grpId = m_chatModel->createGroup(name, memberChatIds);
    if (!grpId.isEmpty()) {
        persistFriendsToVault();
        selectChat(grpId);
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("MESSAGE"), QStringLiteral("SUCCESS"), name.trimmed(),
            QStringLiteral("Создана группа «%1» (%2 участников)").arg(name.trimmed()).arg(memberChatIds.size()));
        return true;
    }
    return false;
}

void AppController::enqueueFileJob(const QueuedFileJob &job) {
    m_fileQueue.push_back(job);
    if (!m_fileJobRunning) {
        processNextFileJob();
    }
}

void AppController::processNextFileJob() {
    if (m_fileQueue.empty()) {
        m_fileJobRunning = false;
        return;
    }

    m_currentFileJob = m_fileQueue.front();
    m_fileQueue.erase(m_fileQueue.begin());
    m_fileJobRunning = true;

    const bool isBundleJob = !m_currentFileJob.bundlePaths.isEmpty();
    QFileInfo fi(m_currentFileJob.filePath);
    const bool isDirJob = isBundleJob || m_currentFileJob.isFolder || fi.isDir();
    const QString labelName =
        isBundleJob ? QStringLiteral("📁 %1 (%2 файлов)")
                          .arg(m_currentFileJob.bundleName)
                          .arg(m_currentFileJob.bundlePaths.size())
                    : (isDirJob ? (QStringLiteral("📁 ") + QDir(fi.absoluteFilePath()).dirName()) : fi.fileName());
    const QString sizeStr =
        isDirJob ? QStringLiteral("Каталог • SHA-256") : formatSize(static_cast<uint64_t>(fi.size()));
    const QString queueSuffix =
        m_fileQueue.empty() ? QString() : QStringLiteral(" (+%1 в очереди)").arg(m_fileQueue.size());

    startTransferUi(QStringLiteral("Отправка → %1%2").arg(m_currentFileJob.recipientName, queueSuffix), labelName,
                    sizeStr);

    if (isBundleJob) {
        m_client->sendFilesBundleAsync(m_currentFileJob.targetIp, m_currentFileJob.port, m_currentFileJob.bundleName,
                                       m_currentFileJob.bundlePaths, m_deviceAlias, m_currentFileJob.recipientName,
                                       m_currentFileJob.mode, myDeviceId());
    } else if (isDirJob) {
        m_client->sendFolderAsync(m_currentFileJob.targetIp, m_currentFileJob.port, m_currentFileJob.filePath,
                                  m_deviceAlias, m_currentFileJob.recipientName, m_currentFileJob.mode, myDeviceId());
    } else {
        m_client->sendFileAsync(m_currentFileJob.targetIp, m_currentFileJob.port, m_currentFileJob.filePath,
                                m_deviceAlias, m_currentFileJob.recipientName, m_currentFileJob.mode, myDeviceId());
    }
}

void AppController::flushPendingDeliveries() {
    if (m_pendingDeliveries.empty())
        return;

    std::vector<WinDrop::Security::PendingDelivery> remaining;
    bool flushedAny = false;

    for (const auto &pd : m_pendingDeliveries) {
        const auto *peer = m_chatModel->findById(pd.targetChatId);
        if (peer && peer->isOnline && !peer->ip.isEmpty()) {
            const auto mode = pd.isGroupContext ? WinDrop::Net::TargetMode::Group : WinDrop::Net::TargetMode::Direct;

            if (pd.isFile) {
                const bool isDirPending = QFileInfo(pd.textOrFilePath).isDir();
                enqueueFileJob({peer->ip, peer->port, pd.textOrFilePath, peer->title, mode, pd.targetChatId,
                                pd.messageId, isDirPending});
            } else {
                m_client->sendMessageAsync(peer->ip, peer->port, m_deviceAlias, peer->title, pd.textOrFilePath, mode,
                                           myDeviceId());
                markMessageDeliveredInHistory(pd.targetChatId, pd.messageId);
            }

            WinDrop::Audit::AuditLogger::instance().log(
                pd.isFile ? QStringLiteral("TRANSFER") : QStringLiteral("MESSAGE"), QStringLiteral("SUCCESS"), peer->ip,
                QStringLiteral("Отложенная доставка для %1 выполнена при выходе в сеть").arg(peer->title));
            flushedAny = true;
        } else {
            remaining.push_back(pd);
        }
    }

    if (flushedAny) {
        m_pendingDeliveries = std::move(remaining);
        persistFriendsToVault();
    }
}

void AppController::markMessageDeliveredInHistory(const QString &chatId, const QString &messageId) {
    for (auto it = m_chatHistory.begin(); it != m_chatHistory.end(); ++it) {
        for (auto &m : it.value()) {
            if (m.id == messageId) {
                m.isDelivered = true;
                if (it.key() == m_activeChatId) {
                    m_messageModel->markDelivered(messageId);
                }
                persistFriendsToVault();
                return;
            }
        }
    }
    Q_UNUSED(chatId);
}

void AppController::addFriend(const QString &name, const QString &ipInput) {
    QString cleanIp = ipInput.trimmed();
    if (cleanIp.isEmpty())
        return;

    int port = 8000;
    if (cleanIp.contains(':')) {
        bool ok = false;
        int parsedPort = cleanIp.section(':', -1).toInt(&ok);
        if (ok && parsedPort > 0)
            port = parsedPort;
        cleanIp = cleanIp.section(':', 0, 0);
    }

    const QString chatId = m_chatModel->upsertFriend(name, cleanIp, port);
    if (!chatId.isEmpty()) {
        persistFriendsToVault();
        selectChat(chatId);
    }
}

bool AppController::addFriendByInviteCode(const QString &inviteCode) {
    WinDrop::Security::InvitePayload payload;
    QString err;
    if (!WinDrop::Security::ProfileVault::parseInviteCode(inviteCode, payload, err)) {
        emit notificationRequested(QStringLiteral("Ошибка кода-приглашения"), err, true);
        return false;
    }

    if (payload.deviceId == myDeviceId()) {
        emit notificationRequested(QStringLiteral("WinDrop"), QStringLiteral("Это ваш собственный код-приглашение."),
                                   false);
        return false;
    }

    const QString chatId =
        m_chatModel->upsertFriend(payload.name, payload.ip, payload.port, payload.deviceId, payload.publicKey, true);

    if (!chatId.isEmpty()) {
        persistFriendsToVault();
        selectChat(chatId);
        emit notificationRequested(QStringLiteral("Друг добавлен и подтверждён"),
                                   QStringLiteral("Контакт «%1» (%2) сохранён в зашифрованном хранилище. При смене IP "
                                                  "WinDrop узнает его автоматически по криптоключу.")
                                       .arg(payload.name, payload.deviceId),
                                   false);
        return true;
    }
    return false;
}

void AppController::addFriendFromDevice(const QString &deviceId) {
    const DeviceItem *dev = m_deviceModel->findById(deviceId);
    if (!dev)
        return;

    int port = 8000;
    if (dev->id.contains(':')) {
        bool ok = false;
        int p = dev->id.section(':', -1).toInt(&ok);
        if (ok && p > 0)
            port = p;
    }

    const QString chatId = m_chatModel->upsertFriend(dev->alias, dev->ip, port, dev->deviceId, dev->publicKey, false);
    if (!chatId.isEmpty()) {
        persistFriendsToVault();
        selectChat(chatId);
    }
}

void AppController::verifyActiveChatFriend() {
    if (m_chatModel->setFriendVerified(m_activeChatId, true)) {
        persistFriendsToVault();
        WinDrop::Audit::AuditLogger::instance().log(
            QStringLiteral("AUTH"), QStringLiteral("SUCCESS"), activeChatDeviceId(),
            QStringLiteral("Ключ друга «%1» подтверждён по 6-значному коду TOFU").arg(activeChatTitle()));
        emit activeChatChanged();
    }
}

void AppController::setAndroidCanGoBack(bool can) {
    m_androidCanGoBack.store(can);
}

bool AppController::triggerAndroidBack() {
    if (!m_androidCanGoBack.load()) {
        return false;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 prev = m_lastBackMs.load();
    if (now - prev < 180) {
        return true;
    }
    m_lastBackMs.store(now);
    QMetaObject::invokeMethod(this, [this]() { emit androidBackPressed(); }, Qt::QueuedConnection);
    return true;
}

bool AppController::handleNativeAndroidBack() {
    AppController *inst = g_appControllerInstance.load();
    return inst ? inst->triggerAndroidBack() : false;
}

void AppController::setNativeKeyboardHeight(int heightDp) {
    AppController *inst = g_appControllerInstance.load();
    if (!inst)
        return;
    const int clamped = std::max(0, heightDp);
    QMetaObject::invokeMethod(
        inst,
        [inst, clamped]() {
            if (inst->m_androidKeyboardHeight != clamped) {
                inst->m_androidKeyboardHeight = clamped;
                emit inst->androidKeyboardHeightChanged();
            }
        },
        Qt::QueuedConnection);
}

QString AppController::auditLogPath() const {
    return QDir::toNativeSeparators(WinDrop::Audit::AuditLogger::instance().logFilePath());
}

void AppController::setAuditFilter(const QString &category, const QString &searchText) {
    if (m_auditModel) {
        m_auditModel->setFilter(category, searchText);
    }
}

void AppController::verifyAuditIntegrity() {
    int count = 0;
    QString msg;
    const bool ok = WinDrop::Audit::AuditLogger::instance().verifyHashChain(count, msg);
    emit notificationRequested(
        ok ? QStringLiteral("Целостность журнала аудита") : QStringLiteral("Нарушение целостности!"), msg, !ok);
}

void AppController::openAuditLogFile() {
    const QString path = WinDrop::Audit::AuditLogger::instance().logFilePath();
    if (!QFileInfo::exists(path)) {
        emit notificationRequested(QStringLiteral("Журнал аудита"),
                                   QStringLiteral("Файл журнала ещё не создан (пока нет записанных событий)."), false);
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void AppController::clearAuditLog() {
    WinDrop::Audit::AuditLogger::instance().clear();
    WinDrop::Audit::AuditLogger::instance().log(QStringLiteral("SERVER"), QStringLiteral("INFO"), myDeviceId(),
                                                QStringLiteral("Журнал аудита очищен пользователем"));
}

void AppController::removeFriend(const QString &chatId) {
    if (m_chatModel->removeFriend(chatId)) {
        persistFriendsToVault();
        m_chatHistory.remove(chatId);
        if (m_activeChatId == chatId) {
            selectChat(QStringLiteral("broadcast"));
        }
    }
}

void AppController::recordChatMessage(const QString &chatId, const MessageItem &msg, bool incrementUnread) {
    m_chatHistory[chatId].push_back(msg);
    const QString preview = (msg.type == MessageType::File) ? (QStringLiteral("Файл: ") + msg.content) : msg.content;
    m_chatModel->updateLastMessage(chatId, preview, msg.time, incrementUnread);

    if (m_activeChatId == chatId) {
        m_messageModel->appendMessage(msg);
    }

    if (m_saveHistory) {
        persistFriendsToVault();
    }
}

QString AppController::formatSize(uint64_t bytes) {
    const double dBytes = static_cast<double>(bytes);
    if (dBytes >= 1024.0 * 1024.0 * 1024.0) {
        return QString::number(dBytes / (1024.0 * 1024.0 * 1024.0), 'f', 2) + QStringLiteral(" ГБ");
    }
    if (dBytes >= 1024.0 * 1024.0) {
        return QString::number(dBytes / (1024.0 * 1024.0), 'f', 2) + QStringLiteral(" МБ");
    }
    return QString::number(dBytes / 1024.0, 'f', 1) + QStringLiteral(" КБ");
}

void AppController::startTransferSession(const QString &key, const QString &title, const QString &fileName,
                                         const QString &sizeStr, uint64_t totalBytes) {
    ActiveTransferSession sess;
    sess.key = key;
    sess.title = title;
    sess.fileName = fileName;
    sess.sizeStr = sizeStr;
    sess.transferred = 0;
    sess.total = totalBytes;
    sess.timer.restart();
    m_activeTransfers.insert(key, sess);

    m_transferFinished = false;
    m_transferActive = true;
    refreshAggregateTransferUi();
}

void AppController::updateTransferSession(const QString &key, uint64_t transferred, uint64_t total,
                                          const QString &updatedFileName) {
    if (total == 0)
        return;
    auto it = m_activeTransfers.find(key);
    if (it == m_activeTransfers.end()) {
        ActiveTransferSession sess;
        sess.key = key;
        sess.title = QStringLiteral("Передача файла");
        sess.fileName = updatedFileName;
        sess.sizeStr = formatSize(total);
        sess.timer.restart();
        it = m_activeTransfers.insert(key, sess);
    }

    auto &s = it.value();
    if (!updatedFileName.isEmpty()) {
        s.fileName = updatedFileName;
    }
    s.transferred = std::min(transferred, total);
    s.total = total;
    if (s.sizeStr.isEmpty()) {
        s.sizeStr = formatSize(total);
    }

    const qint64 elapsedMs = s.timer.isValid() ? s.timer.elapsed() : 0;
    const qint64 dtMs = elapsedMs - s.lastSpeedMs;
    if (dtMs >= 150 && s.transferred >= s.lastSpeedBytes) {
        const double instMBs = (static_cast<double>(s.transferred - s.lastSpeedBytes) / (1024.0 * 1024.0)) /
                               (static_cast<double>(dtMs) / 1000.0);
        s.smoothedSpeedMBs = (s.smoothedSpeedMBs <= 0.01) ? instMBs : (s.smoothedSpeedMBs * 0.65 + instMBs * 0.35);
        s.lastSpeedBytes = s.transferred;
        s.lastSpeedMs = elapsedMs;
    }

    refreshAggregateTransferUi();
}

void AppController::finishTransferSession(const QString &key, const QString &statusText, bool success) {
    uint64_t doneBytes = 0;
    qint64 doneMs = 0;
    if (auto it = m_activeTransfers.find(key); it != m_activeTransfers.end()) {
        doneBytes = it.value().total;
        doneMs = it.value().timer.isValid() ? it.value().timer.elapsed() : 0;
        m_activeTransfers.erase(it);
    }

    // Если параллельно ещё идут другие передачи — не закрываем TransferCard, а плавно показываем оставшиеся!
    if (!m_activeTransfers.isEmpty()) {
        m_transferFinished = false;
        m_transferActive = true;
        refreshAggregateTransferUi();
        return;
    }

    if (!success && statusText.isEmpty()) {
        cancelTransfer();
        return;
    }

    m_transferProgress = success ? 100 : m_transferProgress;
    QString finalStats = statusText;
    if (success && doneMs > 0 && doneBytes >= 256 * 1024) {
        const double avgMBs =
            (static_cast<double>(doneBytes) / (1024.0 * 1024.0)) / (static_cast<double>(doneMs) / 1000.0);
        if (avgMBs >= 0.1) {
            finalStats += QStringLiteral(" • %1 МБ/с").arg(avgMBs, 0, 'f', 1);
        }
    }
    m_transferStats = finalStats;
    m_transferFinished = true;
    emit transferStateChanged();
}

void AppController::refreshAggregateTransferUi(const QString &) {
    const int count = m_activeTransfers.size();
    if (count == 0)
        return;

    if (count == 1) {
        const auto &s = m_activeTransfers.cbegin().value();
        m_transferTitle = s.title;
        m_transferFileInfo = s.sizeStr.isEmpty() ? s.fileName : QStringLiteral("%1 (%2)").arg(s.fileName, s.sizeStr);

        if (s.total > 0) {
            m_transferProgress = static_cast<int>((s.transferred * 100) / s.total);
            QString stats = QStringLiteral("%1% • %2 / %3")
                                .arg(m_transferProgress)
                                .arg(formatSize(s.transferred), formatSize(s.total));
            if (s.smoothedSpeedMBs >= 0.05) {
                stats += QStringLiteral(" • %1 МБ/с").arg(s.smoothedSpeedMBs, 0, 'f', 1);
                if (s.transferred < s.total) {
                    const double remMB = static_cast<double>(s.total - s.transferred) / (1024.0 * 1024.0);
                    const int etaSec = static_cast<int>(remMB / s.smoothedSpeedMBs + 0.5);
                    if (etaSec >= 60) {
                        stats += QStringLiteral(" • ~%1м %2с").arg(etaSec / 60).arg(etaSec % 60);
                    } else if (etaSec >= 1) {
                        stats += QStringLiteral(" • ~%1с").arg(etaSec);
                    }
                }
            }
            m_transferStats = stats;
        } else {
            m_transferProgress = 0;
            m_transferStats = QStringLiteral("0% • Подключение к сокету...");
        }
    } else {
        uint64_t sumTransferred = 0;
        uint64_t sumTotal = 0;
        double sumSpeedMBs = 0.0;
        QStringList names;
        int incomingCount = 0;
        for (auto it = m_activeTransfers.cbegin(); it != m_activeTransfers.cend(); ++it) {
            const auto &s = it.value();
            sumTransferred += s.transferred;
            sumTotal += s.total;
            sumSpeedMBs += s.smoothedSpeedMBs;
            if (!s.fileName.isEmpty())
                names.push_back(s.fileName);
            if (s.key.startsWith(QStringLiteral("in_")))
                ++incomingCount;
        }

        m_transferTitle = (incomingCount == count) ? QStringLiteral("Параллельный приём (%1 файлов)").arg(count)
                                                   : QStringLiteral("Активные передачи (%1)").arg(count);
        m_transferFileInfo = names.join(QStringLiteral(" • "));

        if (sumTotal > 0) {
            m_transferProgress = static_cast<int>((std::min(sumTransferred, sumTotal) * 100) / sumTotal);
            QString stats = QStringLiteral("%1% • %2 / %3")
                                .arg(m_transferProgress)
                                .arg(formatSize(sumTransferred), formatSize(sumTotal));
            if (sumSpeedMBs >= 0.05) {
                stats += QStringLiteral(" • %1 МБ/с").arg(sumSpeedMBs, 0, 'f', 1);
                if (sumTransferred < sumTotal) {
                    const double remMB = static_cast<double>(sumTotal - sumTransferred) / (1024.0 * 1024.0);
                    const int etaSec = static_cast<int>(remMB / sumSpeedMBs + 0.5);
                    if (etaSec >= 60) {
                        stats += QStringLiteral(" • ~%1м %2с").arg(etaSec / 60).arg(etaSec % 60);
                    } else if (etaSec >= 1) {
                        stats += QStringLiteral(" • ~%1с").arg(etaSec);
                    }
                }
            }
            m_transferStats = stats;
        } else {
            m_transferProgress = 0;
            m_transferStats = QStringLiteral("Подключение...");
        }
    }

    m_transferFinished = false;
    m_transferActive = true;
    emit transferStateChanged();
}

void AppController::startTransferUi(const QString &title, const QString &fileName, const QString &sizeStr) {
    startTransferSession(QStringLiteral("out_client"), title, fileName, sizeStr, 0);
}

void AppController::updateTransferUi(uint64_t transferred, uint64_t total) {
    updateTransferSession(QStringLiteral("out_client"), transferred, total);
}

void AppController::finishTransferUi(const QString &statusText) {
    finishTransferSession(QStringLiteral("out_client"), statusText, true);
}
