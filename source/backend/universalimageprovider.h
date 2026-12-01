#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QQuickAsyncImageProvider>
#include <QSize>
#include <QString>

class UniversalImageProvider : public QQuickAsyncImageProvider {
public:
    UniversalImageProvider();
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    QMutex m_cacheMutex;
    QCache<QString, QImage> m_cache;
};
