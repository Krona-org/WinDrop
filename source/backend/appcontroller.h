#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

#include "audit.h"
#include "chatmodels_qml.h"
#include "client.h"
#include "devicelistmodel.h"
#include "discovery.h"
#include "localsendmodels.h"
#include "profilevault.h"
#include "server.h"

class AppController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // --- Состояния интерфейса ---
    Q_PROPERTY(DeviceListModel *deviceModel READ deviceModel CONSTANT)
    Q_PROPERTY(ChatListModel *chatModel READ chatModel CONSTANT)
    Q_PROPERTY(MessageListModel *messageModel READ messageModel CONSTANT)
    Q_PROPERTY(WinDrop::Audit::AuditLogModel *auditModel READ auditModel CONSTANT)
    Q_PROPERTY(QString auditLogPath READ auditLogPath CONSTANT)

    // P2P Profile & Cryptographic Auth state
    Q_PROPERTY(bool isAuthenticated READ isAuthenticated NOTIFY authStateChanged)
    Q_PROPERTY(bool hasExistingProfile READ hasExistingProfile NOTIFY authStateChanged)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(QString authError READ authError NOTIFY authErrorChanged)
    Q_PROPERTY(QString myDeviceId READ myDeviceId NOTIFY authStateChanged)
    Q_PROPERTY(QString myInviteCode READ myInviteCode NOTIFY networkStatusChanged)

    Q_PROPERTY(QString deviceAlias READ deviceAlias WRITE setDeviceAlias NOTIFY deviceAliasChanged)
    Q_PROPERTY(QString localIp READ localIp NOTIFY networkStatusChanged)
    Q_PROPERTY(int serverPort READ serverPort NOTIFY networkStatusChanged)
    Q_PROPERTY(bool serverRunning READ serverRunning NOTIFY networkStatusChanged)
    Q_PROPERTY(QString downloadFolder READ downloadFolder WRITE setDownloadFolder NOTIFY downloadFolderChanged)
    Q_PROPERTY(bool androidStorageGranted READ androidStorageGranted NOTIFY androidStorageStatusChanged)
    Q_PROPERTY(int quickSaveMode READ quickSaveMode WRITE setQuickSaveMode NOTIFY quickSaveChanged)
    Q_PROPERTY(bool quickSave READ quickSave WRITE setQuickSave NOTIFY quickSaveChanged)
    Q_PROPERTY(bool quickSaveFriends READ quickSaveFriends WRITE setQuickSaveFriends NOTIFY quickSaveChanged)
    Q_PROPERTY(bool animationsEnabled READ animationsEnabled WRITE setAnimationsEnabled NOTIFY animationsEnabledChanged)
    Q_PROPERTY(bool saveHistory READ saveHistory WRITE setSaveHistory NOTIFY saveHistoryChanged)

    // Selection state
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY selectionChanged)
    Q_PROPERTY(QString selectionName READ selectionName NOTIFY selectionChanged)
    Q_PROPERTY(QString selectionSize READ selectionSize NOTIFY selectionChanged)
    Q_PROPERTY(QString selectionIcon READ selectionIcon NOTIFY selectionChanged)

    // Transfer progress state
    Q_PROPERTY(bool transferActive READ transferActive NOTIFY transferStateChanged)
    Q_PROPERTY(QString transferTitle READ transferTitle NOTIFY transferStateChanged)
    Q_PROPERTY(QString transferFileInfo READ transferFileInfo NOTIFY transferStateChanged)
    Q_PROPERTY(int transferProgress READ transferProgress NOTIFY transferStateChanged)
    Q_PROPERTY(QString transferStats READ transferStats NOTIFY transferStateChanged)
    Q_PROPERTY(bool transferFinished READ transferFinished NOTIFY transferStateChanged)

    // Incoming file confirmation dialog state
    Q_PROPERTY(bool incomingPromptVisible READ incomingPromptVisible NOTIFY incomingPromptChanged)
    Q_PROPERTY(QString incomingFileName READ incomingFileName NOTIFY incomingPromptChanged)
    Q_PROPERTY(QString incomingFileSize READ incomingFileSize NOTIFY incomingPromptChanged)
    Q_PROPERTY(QString incomingSender READ incomingSender NOTIFY incomingPromptChanged)

    // Active chat state + TOFU verification
    Q_PROPERTY(QString activeChatId READ activeChatId NOTIFY activeChatChanged)
    Q_PROPERTY(QString activeChatTitle READ activeChatTitle NOTIFY activeChatChanged)
    Q_PROPERTY(QString activeChatSubtitle READ activeChatSubtitle NOTIFY activeChatChanged)
    Q_PROPERTY(QString activeChatAvatar READ activeChatAvatar NOTIFY activeChatChanged)
    Q_PROPERTY(bool activeChatOnline READ activeChatOnline NOTIFY activeChatChanged)
    Q_PROPERTY(bool activeChatIsBroadcast READ activeChatIsBroadcast NOTIFY activeChatChanged)
    Q_PROPERTY(bool activeChatIsGroup READ activeChatIsGroup NOTIFY activeChatChanged)
    Q_PROPERTY(bool activeChatIsFriend READ activeChatIsFriend NOTIFY activeChatChanged)
    Q_PROPERTY(bool activeChatVerified READ activeChatVerified NOTIFY activeChatChanged)
    Q_PROPERTY(QString activeChatDeviceId READ activeChatDeviceId NOTIFY activeChatChanged)
    Q_PROPERTY(bool activeChatHasPublicKey READ activeChatHasPublicKey NOTIFY activeChatChanged)
    Q_PROPERTY(QString activeChatSafetyCode READ activeChatSafetyCode NOTIFY activeChatChanged)
    Q_PROPERTY(int androidKeyboardHeight READ androidKeyboardHeight NOTIFY androidKeyboardHeightChanged)
    Q_PROPERTY(bool hasPendingShare READ hasPendingShare NOTIFY pendingShareChanged)
    Q_PROPERTY(QString pendingShareSummary READ pendingShareSummary NOTIFY pendingShareChanged)

    // --- --- ---

  public:
    explicit AppController(QObject *parent = nullptr);
    ~AppController() override;

    DeviceListModel *deviceModel() const { return m_deviceModel; }
    ChatListModel *chatModel() const { return m_chatModel; }
    MessageListModel *messageModel() const { return m_messageModel; }
    WinDrop::Audit::AuditLogModel *auditModel() const { return m_auditModel; }
    QString auditLogPath() const;

    bool isAuthenticated() const { return m_vault.isUnlocked(); }
    bool hasExistingProfile() const { return WinDrop::Security::ProfileVault::hasAnyProfile(); }
    QVariantList profiles() const;
    QString authError() const { return m_authError; }
    QString myDeviceId() const { return m_vault.isUnlocked() ? m_vault.identity().deviceId : QString(); }
    QString myInviteCode() const;

    QString deviceAlias() const { return m_deviceAlias; }
    void setDeviceAlias(const QString &alias);

    QString localIp() const { return m_localIp; }
    int serverPort() const;
    bool serverRunning() const;

    QString downloadFolder() const { return m_downloadFolder; }
    void setDownloadFolder(const QString &path);
    bool androidStorageGranted() const { return m_androidStorageGranted; }

    int quickSaveMode() const { return m_quickSaveMode; }
    void setQuickSaveMode(int mode);

    bool quickSave() const { return m_quickSaveMode == 2; }
    void setQuickSave(bool enabled);

    bool quickSaveFriends() const { return m_quickSaveFriends; }
    void setQuickSaveFriends(bool enabled);

    bool animationsEnabled() const { return m_animationsEnabled; }
    void setAnimationsEnabled(bool enabled);

    bool saveHistory() const { return m_saveHistory; }
    void setSaveHistory(bool enabled);

    bool hasSelection() const { return !m_selectedPayload.empty(); }
    int selectionCount() const { return static_cast<int>(m_selectedPayload.size()); }
    QString selectionName() const;
    QString selectionSize() const;
    QString selectionIcon() const;

    bool transferActive() const { return m_transferActive; }
    QString transferTitle() const { return m_transferTitle; }
    QString transferFileInfo() const { return m_transferFileInfo; }
    int transferProgress() const { return m_transferProgress; }
    QString transferStats() const { return m_transferStats; }
    bool transferFinished() const { return m_transferFinished; }

    bool incomingPromptVisible() const { return m_incomingPromptVisible; }
    QString incomingFileName() const { return m_incomingFileName; }
    QString incomingFileSize() const { return m_incomingFileSize; }
    QString incomingSender() const { return m_incomingSender; }

    QString activeChatId() const { return m_activeChatId; }
    QString activeChatTitle() const;
    QString activeChatSubtitle() const;
    QString activeChatAvatar() const;
    bool activeChatOnline() const;
    bool activeChatIsBroadcast() const;
    bool activeChatIsGroup() const;
    bool activeChatIsFriend() const;
    bool activeChatVerified() const;
    QString activeChatDeviceId() const;
    bool activeChatHasPublicKey() const;
    QString activeChatSafetyCode() const;

    static AppController *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    // --- QML кнопки для вызова C++ методов
    // P2P Profile Auth actions
    Q_INVOKABLE bool createProfile(const QString &displayName, const QString &password, const QString &confirmPassword,
                                   bool rememberMe = false);
    Q_INVOKABLE bool unlockProfile(const QString &profileId, const QString &password, bool rememberMe = false);
    Q_INVOKABLE bool importProfile(const QUrl &fileUrl, const QString &password, bool rememberMe = false);
    Q_INVOKABLE void exportProfileToDownloads();
    Q_INVOKABLE bool deleteLocalProfile(const QString &profileId);
    Q_INVOKABLE void lockProfile();
    Q_INVOKABLE void clearAuthError();
    Q_INVOKABLE void copyInviteCode();
    Q_INVOKABLE void copyDeviceId();

    // Transfer & Selection actions
    Q_INVOKABLE void selectLocalFiles(const QList<QUrl> &urls);
    Q_INVOKABLE void selectLocalFolder(const QUrl &folderUrl);
    Q_INVOKABLE void selectTextMessage(const QString &text);
    Q_INVOKABLE void selectFromClipboard();
    Q_INVOKABLE void handleDroppedText(const QString &text);
    Q_INVOKABLE void clearSelection();

    Q_INVOKABLE void sendToDevice(const QString &deviceId);
    Q_INVOKABLE void addManualDevice(const QString &ipInput);
    Q_INVOKABLE void refreshDevices();
    Q_INVOKABLE void cancelTransfer();

    Q_INVOKABLE void setDownloadFolderFromUrl(const QUrl &folderUrl);
    Q_INVOKABLE void openDownloadFolder();
    Q_INVOKABLE void requestAndroidStorageAccess();
    Q_INVOKABLE void restartServer();
    Q_INVOKABLE void stopServer();
    Q_INVOKABLE void respondIncomingTransfer(bool accepted);

    // Chat / Messenger actions
    Q_INVOKABLE void setCurrentTabIndex(int index);
    Q_INVOKABLE void selectChat(const QString &chatId);
    Q_INVOKABLE void setChatFilter(const QString &filter);
    Q_INVOKABLE void sendChatMessage(const QString &text);
    Q_INVOKABLE void sendChatMessageWithReply(const QString &text, const QString &replySender,
                                              const QString &replySnippet);
    Q_INVOKABLE void sendChatFile(const QUrl &fileUrl);
    Q_INVOKABLE void sendChatFiles(const QList<QUrl> &urls);
    Q_INVOKABLE void sendChatFolder(const QUrl &folderUrl);
    Q_INVOKABLE void openChatFile(const QString &filePath, const QString &fileName = {});
    Q_INVOKABLE bool isImagePath(const QString &filePath, const QString &fileName = {}) const;
    Q_INVOKABLE QUrl imagePreviewUrl(const QString &filePath) const;
    Q_INVOKABLE QVariantMap albumPreviewInfo(const QString &filePath) const;
    Q_INVOKABLE bool pasteImageFromClipboard();
    Q_INVOKABLE void sendClipboardNow();
    Q_INVOKABLE void copyTextToClipboard(const QString &text);
    Q_INVOKABLE void openExternalLink(const QString &url);
    Q_INVOKABLE void clearActiveChatHistory();
    Q_INVOKABLE void deleteMessages(const QStringList &messageIds);
    Q_INVOKABLE void copyMessagesByIds(const QStringList &messageIds);
    Q_INVOKABLE void requestQuitApp();
    Q_INVOKABLE QVariantList listFolderEntries(const QString &dirPath) const;
    Q_INVOKABLE QString parentFolderPath(const QString &currentPath, const QString &rootPath) const;
    Q_INVOKABLE void exportLocalFileToDownloads(const QString &localPath);

    // Android ACTION_SEND / ACTION_SEND_MULTIPLE share bridge
    bool hasPendingShare() const { return !m_pendingSharePaths.isEmpty() || !m_pendingShareText.isEmpty(); }
    QString pendingShareSummary() const;
    Q_INVOKABLE void sendPendingShareToActiveChat();
    Q_INVOKABLE void discardPendingShare();
    static void handleNativeAndroidShare(const QStringList &filePaths, const QString &sharedText);
    Q_INVOKABLE void addFriend(const QString &name, const QString &ipInput);
    Q_INVOKABLE bool addFriendByInviteCode(const QString &inviteCode);
    Q_INVOKABLE void addFriendFromDevice(const QString &deviceId);
    Q_INVOKABLE void promoteActiveChatToFriend();
    Q_INVOKABLE bool createGroupChat(const QString &name, const QStringList &memberChatIds);
    Q_INVOKABLE void verifyActiveChatFriend();
    Q_INVOKABLE void removeFriend(const QString &chatId);

    // Android Back button & keyboard height bridge
    Q_INVOKABLE void setAndroidCanGoBack(bool can);
    bool androidCanGoBack() const { return m_androidCanGoBack.load(); }
    bool triggerAndroidBack();
    static bool handleNativeAndroidBack();

    int androidKeyboardHeight() const { return m_androidKeyboardHeight; }
    static void setNativeKeyboardHeight(int heightDp);
    static void handleNativeStorageAccessChanged(bool granted, const QString &publicDir);

    // Audit actions
    Q_INVOKABLE void setAuditFilter(const QString &category, const QString &searchText);
    Q_INVOKABLE void verifyAuditIntegrity();
    Q_INVOKABLE void openAuditLogFile();
    Q_INVOKABLE void clearAuditLog();

    //---------------------------

  signals:
    void authStateChanged();
    void profilesChanged();
    void authErrorChanged();
    void deviceAliasChanged();
    void networkStatusChanged();
    void downloadFolderChanged();
    void quickSaveChanged();
    void animationsEnabledChanged();
    void saveHistoryChanged();
    void selectionChanged();
    void transferStateChanged();
    void incomingPromptChanged();
    void activeChatChanged();
    void switchTabRequested(int index);
    void notificationRequested(const QString &title, const QString &message, bool isError);
    void trayNotificationRequested(const QString &title, const QString &message);
    void quitRequested();
    void folderViewerRequested(const QString &rootPath, const QString &title);
    void androidBackPressed();
    void androidKeyboardHeightChanged();
    void androidStorageStatusChanged();
    void pendingShareChanged();

  private:
    /// @brief Структура очереди исходящих передач
    struct QueuedFileJob {
        QString targetIp; ///< Адрес получателя
        int port = 8000;  ///< Порт получателя
        QString filePath;
        QString recipientName;                                            ///< Имя получаеля для заголовка пакета
        WinDrop::Net::TargetMode mode = WinDrop::Net::TargetMode::Direct; ///< Режим доставки
        QString chatId;                                                   ///< Привязка задачи к конкретному чату
        QString messageId;                                                ///< и сообщению
        bool isFolder = false;
        QString bundleName;
        QStringList bundlePaths;
    };

    struct ActiveTransferSession {
        QString key;
        QString title;
        QString fileName;
        QString sizeStr;
        uint64_t transferred = 0;
        uint64_t total = 0;
        uint64_t lastSpeedBytes = 0;
        qint64 lastSpeedMs = 0;
        double smoothedSpeedMBs = 0.0;
        QElapsedTimer timer;
    };

    struct PendingConfirm {
        QString fileName;
        QString sizeStr;
        QString sender;
        bool decided = false;
        bool accepted = false;
    };

    static QString formatSize(uint64_t bytes);
    void finishUnlockInitialization(const QString &auditMessage);
    void startNetworkServices();
    void stopNetworkServices();
    void persistFriendsToVault();
    void enqueueFileJob(const QueuedFileJob &job);
    void processNextFileJob();
    void flushPendingDeliveries();
    void markMessageDeliveredInHistory(const QString &chatId, const QString &messageId);
    void startTransferSession(const QString &key, const QString &title, const QString &fileName, const QString &sizeStr,
                              uint64_t totalBytes = 0);
    void updateTransferSession(const QString &key, uint64_t transferred, uint64_t total,
                               const QString &updatedFileName = {});
    void finishTransferSession(const QString &key, const QString &statusText, bool success = true);
    void refreshAggregateTransferUi(const QString &completedStatus = {});
    void startTransferUi(const QString &title, const QString &fileName, const QString &sizeStr);
    void updateTransferUi(uint64_t transferred, uint64_t total);
    void finishTransferUi(const QString &statusText);
    void recordChatMessage(const QString &chatId, const MessageItem &msg, bool incrementUnread);

    WinDrop::Security::ProfileVault m_vault;
    QString m_authError;

    WinDrop::Net::Server *m_server = nullptr;
    WinDrop::Net::Client *m_client = nullptr;
    WinDrop::Net::DiscoveryService *m_discovery = nullptr;
    DeviceListModel *m_deviceModel = nullptr;
    ChatListModel *m_chatModel = nullptr;
    MessageListModel *m_messageModel = nullptr;
    WinDrop::Audit::AuditLogModel *m_auditModel = nullptr;

    QString m_deviceAlias = QStringLiteral("WinDrop Master");
    QString m_localIp;
    QString m_downloadFolder;
    int m_quickSaveMode = 0;
    bool m_quickSaveFriends = true;
    bool m_animationsEnabled = true;
    bool m_saveHistory = true;
    int m_currentTabIndex = 0;

    QString m_selectedFilePath;
    std::vector<PayloadItem> m_selectedPayload;
    std::vector<DeviceItem> m_discoveredDevices;

    QString m_activeChatId = QStringLiteral("broadcast");
    QHash<QString, std::vector<MessageItem>> m_chatHistory;
    std::vector<WinDrop::Security::PendingDelivery> m_pendingDeliveries;
    std::vector<QueuedFileJob> m_fileQueue;
    bool m_fileJobRunning = false;
    QueuedFileJob m_currentFileJob;

    bool m_transferActive = false;
    QString m_transferTitle;
    QString m_transferFileInfo;
    int m_transferProgress = 0;
    QString m_transferStats;
    bool m_transferFinished = false;
    QElapsedTimer m_transferTimer;
    uint64_t m_transferTotalBytes = 0;
    uint64_t m_lastSpeedBytes = 0;
    qint64 m_lastSpeedMs = 0;
    double m_smoothedSpeedMBs = 0.0;

    QHash<QString, ActiveTransferSession> m_activeTransfers;

    std::mutex m_confirmMutex;
    std::condition_variable m_confirmCv;
    std::deque<std::shared_ptr<PendingConfirm>> m_confirmQueue;
    bool m_shuttingDown = false;
    std::atomic<bool> m_androidCanGoBack{false};
    std::atomic<qint64> m_lastBackMs{0};
    int m_androidKeyboardHeight = 0;
    bool m_androidStorageGranted = true;
    QStringList m_pendingSharePaths;
    QString m_pendingShareText;

    bool m_incomingPromptVisible = false;
    QString m_incomingFileName;
    QString m_incomingFileSize;
    QString m_incomingSender;
    mutable QHash<QString, QVariantMap> m_albumCache;
};
