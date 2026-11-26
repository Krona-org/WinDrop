#pragma once

#include <QAbstractListModel>
#include <QString>
#include <mutex>
#include <vector>

namespace WinDrop::Audit {

struct AuditEntry {
    QString timestamp; // "yyyy-MM-dd HH:mm:ss"
    QString category;  // "SERVER", "AUTH", "NETWORK", "MESSAGE", "TRANSFER"
    QString status;    // "INFO", "SUCCESS", "WARN", "ERROR"
    QString source;    // IP / DeviceID / "local"
    QString details;   // Описание события
    QString hash;      // Короткий SHA-256 hash-chain (8 hex символов)
};

class AuditLogModel;

class AuditLogger {
public:
    static AuditLogger &instance();

    void log(const QString &category,
             const QString &status,
             const QString &source,
             const QString &details);

    void attachModel(AuditLogModel *model);
    void detachModel(AuditLogModel *model);

    std::vector<AuditEntry> snapshot() const;
    QString logFilePath() const;
    bool verifyHashChain(int &outCheckedCount, QString &outMessage) const;
    void clear();

private:
    AuditLogger();
    void loadFromDisk();
    static QString computeEntryHash(const QString &prevHash, const AuditEntry &entry);
    static QString formatLine(const AuditEntry &entry);
    static bool parseLine(const QString &line, AuditEntry &outEntry);

    mutable std::mutex m_mutex;
    std::vector<AuditEntry> m_entries;
    QString m_lastHash = QStringLiteral("00000000");
    AuditLogModel *m_model = nullptr;
};

class AuditLogModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countChanged)

public:
    enum Roles {
        TimestampRole = Qt::UserRole + 1,
        CategoryRole,
        StatusRole,
        SourceRole,
        DetailsRole,
        HashRole
    };

    explicit AuditLogModel(QObject *parent = nullptr);
    ~AuditLogModel() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int totalCount() const { return static_cast<int>(m_all.size()); }

    void setFilter(const QString &category, const QString &searchText);
    void reloadFromLogger();
    void appendEntryFromAnyThread(const AuditEntry &entry);

signals:
    void countChanged();

private:
    void rebuildFiltered();

    std::vector<AuditEntry> m_all;
    std::vector<size_t> m_visible;
    QString m_categoryFilter = QStringLiteral("ALL");
    QString m_searchText;
};

} // namespace WinDrop::Audit
