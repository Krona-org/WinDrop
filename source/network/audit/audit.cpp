#include "audit.h"
#include "cryptoengine.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMetaObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>

namespace WinDrop::Audit {

AuditLogger &AuditLogger::instance() {
    static AuditLogger inst;
    return inst;
}

AuditLogger::AuditLogger() {
    loadFromDisk();
}

QString AuditLogger::logFilePath() const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/windrop_audit.log");
}

QString AuditLogger::computeEntryHash(const QString &prevHash, const AuditEntry &entry) {
    const QString payload = prevHash + QLatin1Char('|') +
                            entry.timestamp + QLatin1Char('|') +
                            entry.category + QLatin1Char('|') +
                            entry.status + QLatin1Char('|') +
                            entry.source + QLatin1Char('|') +
                            entry.details;
    const QByteArray digest = WinDrop::Security::CryptoEngine::sha256(payload.toUtf8());
    return QString::fromLatin1(digest.left(4).toHex());
}

QString AuditLogger::formatLine(const AuditEntry &entry) {
    return QStringLiteral("[%1] [%2] [%3] %4 | %5 [hash:%6]")
        .arg(entry.timestamp, entry.category, entry.status, entry.source, entry.details, entry.hash);
}

bool AuditLogger::parseLine(const QString &line, AuditEntry &outEntry) {
    static const QRegularExpression re(
        QStringLiteral(R"(^\[([^\]]+)\]\s+\[([^\]]+)\]\s+\[([^\]]+)\]\s+([^|]+)\|\s+(.*)\s+\[hash:([0-9a-fA-F]{8})\]$)"));
    const auto match = re.match(line.trimmed());
    if (!match.hasMatch()) return false;

    outEntry.timestamp = match.captured(1);
    outEntry.category = match.captured(2);
    outEntry.status = match.captured(3);
    outEntry.source = match.captured(4).trimmed();
    outEntry.details = match.captured(5).trimmed();
    outEntry.hash = match.captured(6).toLower();
    return true;
}

void AuditLogger::loadFromDisk() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_entries.clear();
    m_lastHash = QStringLiteral("00000000");

    QFile file(logFilePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine();
        AuditEntry entry;
        if (parseLine(line, entry)) {
            m_lastHash = entry.hash;
            m_entries.push_back(entry);
        }
    }

    // Держим в памяти последние 500 записей (полная история всегда в файле)
    if (m_entries.size() > 500) {
        m_entries.erase(m_entries.begin(), m_entries.end() - 500);
    }
}

void AuditLogger::log(const QString &category,
                      const QString &status,
                      const QString &source,
                      const QString &details) {
    AuditEntry entry;
    entry.timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    entry.category = category;
    entry.status = status;
    entry.source = source.isEmpty() ? QStringLiteral("local") : source;
    entry.details = details;
    entry.details.replace('\n', ' ').replace('\r', ' ');

    AuditLogModel *targetModel = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        entry.hash = computeEntryHash(m_lastHash, entry);
        m_lastHash = entry.hash;
        m_entries.push_back(entry);
        if (m_entries.size() > 500) {
            m_entries.erase(m_entries.begin());
        }

        QFile file(logFilePath());
        if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            QTextStream out(&file);
            out << formatLine(entry) << '\n';
        }
        targetModel = m_model;
    }

    if (targetModel) {
        targetModel->appendEntryFromAnyThread(entry);
    }
}

void AuditLogger::attachModel(AuditLogModel *model) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_model = model;
}

void AuditLogger::detachModel(AuditLogModel *model) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_model == model) {
        m_model = nullptr;
    }
}

std::vector<AuditEntry> AuditLogger::snapshot() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_entries;
}

bool AuditLogger::verifyHashChain(int &outCheckedCount, QString &outMessage) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    outCheckedCount = 0;

    QFile file(logFilePath());
    if (!file.exists()) {
        outMessage = QStringLiteral("Журнал аудита пуст (файл ещё не создан).");
        return true;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        outMessage = QStringLiteral("Не удалось открыть файл журнала для проверки.");
        return false;
    }

    QTextStream in(&file);
    QString prevHash = QStringLiteral("00000000");
    int lineNo = 0;

    while (!in.atEnd()) {
        const QString line = in.readLine();
        if (line.trimmed().isEmpty()) continue;
        ++lineNo;

        AuditEntry entry;
        if (!parseLine(line, entry)) {
            outMessage = QStringLiteral("Нарушен формат журнала в строке %1.").arg(lineNo);
            return false;
        }

        const QString expected = computeEntryHash(prevHash, entry);
        if (expected != entry.hash) {
            outMessage = QStringLiteral("Обнаружена модификация журнала в строке %1 (ожидался хеш %2, найден %3).")
                             .arg(lineNo)
                             .arg(expected, entry.hash);
            return false;
        }

        prevHash = entry.hash;
        ++outCheckedCount;
    }

    outMessage = QStringLiteral("Целостность подтверждена: проверено %1 записей (SHA-256 hash-chain).").arg(outCheckedCount);
    return true;
}

void AuditLogger::clear() {
    AuditLogModel *targetModel = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.clear();
        m_lastHash = QStringLiteral("00000000");
        QFile::remove(logFilePath());
        targetModel = m_model;
    }

    if (targetModel) {
        QMetaObject::invokeMethod(targetModel, [targetModel]() {
            targetModel->reloadFromLogger();
        }, Qt::QueuedConnection);
    }
}

// ======================== AuditLogModel ========================

AuditLogModel::AuditLogModel(QObject *parent)
    : QAbstractListModel(parent) {
    reloadFromLogger();
    AuditLogger::instance().attachModel(this);
}

AuditLogModel::~AuditLogModel() {
    AuditLogger::instance().detachModel(this);
}

int AuditLogModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_visible.size());
}

QVariant AuditLogModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        index.row() >= static_cast<int>(m_visible.size())) {
        return {};
    }

    // Новые записи отображаем сверху таблицы
    const auto &e = m_all[m_visible[static_cast<size_t>(index.row())]];
    switch (role) {
    case TimestampRole: return e.timestamp;
    case CategoryRole:  return e.category;
    case StatusRole:    return e.status;
    case SourceRole:    return e.source;
    case DetailsRole:   return e.details;
    case HashRole:      return e.hash;
    default:            return {};
    }
}

QHash<int, QByteArray> AuditLogModel::roleNames() const {
    return {
        {TimestampRole, "timestamp"},
        {CategoryRole,  "category"},
        {StatusRole,    "status"},
        {SourceRole,    "source"},
        {DetailsRole,   "details"},
        {HashRole,      "hash"}
    };
}

void AuditLogModel::setFilter(const QString &category, const QString &searchText) {
    m_categoryFilter = category.isEmpty() ? QStringLiteral("ALL") : category;
    m_searchText = searchText.trimmed().toLower();
    rebuildFiltered();
}

void AuditLogModel::reloadFromLogger() {
    m_all = AuditLogger::instance().snapshot();
    rebuildFiltered();
}

void AuditLogModel::appendEntryFromAnyThread(const AuditEntry &entry) {
    QMetaObject::invokeMethod(this, [this, entry]() {
        m_all.push_back(entry);
        if (m_all.size() > 500) {
            m_all.erase(m_all.begin());
        }
        rebuildFiltered();
    }, Qt::QueuedConnection);
}

void AuditLogModel::rebuildFiltered() {
    beginResetModel();
    m_visible.clear();

    // Идём с конца, чтобы самые свежие события были вверху таблицы
    for (int i = static_cast<int>(m_all.size()) - 1; i >= 0; --i) {
        const auto &e = m_all[static_cast<size_t>(i)];
        if (m_categoryFilter != QStringLiteral("ALL") && e.category != m_categoryFilter) {
            continue;
        }
        if (!m_searchText.isEmpty()) {
            const bool match = e.details.toLower().contains(m_searchText) ||
                               e.source.toLower().contains(m_searchText) ||
                               e.category.toLower().contains(m_searchText) ||
                               e.status.toLower().contains(m_searchText) ||
                               e.hash.toLower().contains(m_searchText);
            if (!match) continue;
        }
        m_visible.push_back(static_cast<size_t>(i));
    }

    endResetModel();
    emit countChanged();
}

} // namespace WinDrop::Audit
