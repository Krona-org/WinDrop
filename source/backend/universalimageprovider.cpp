#include "universalimageprovider.h"

#include <QByteArray>
#include <QFileInfo>
#include <QImageReader>
#include <QMutexLocker>
#include <QPointer>
#include <QRunnable>
#include <QThreadPool>
#include <QUrl>
#include <algorithm>
#include <atomic>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <objbase.h>
#include <wincodec.h>
#include <windows.h>
#endif

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif

namespace {

QSize computeTargetSize(const QSize &orig, const QSize &requestedSize) {
    if (!orig.isValid() || orig.width() <= 0 || orig.height() <= 0) return {};
    if (!requestedSize.isValid() || (requestedSize.width() <= 0 && requestedSize.height() <= 0)) return orig;

    QSize target = orig;
    if (requestedSize.width() > 0 && requestedSize.height() > 0) {
        if (orig.width() > requestedSize.width() || orig.height() > requestedSize.height()) {
            target = orig.scaled(requestedSize, Qt::KeepAspectRatio);
        }
    } else if (requestedSize.width() > 0 && orig.width() > requestedSize.width()) {
        target = QSize(requestedSize.width(), std::max(1, (orig.height() * requestedSize.width()) / orig.width()));
    } else if (requestedSize.height() > 0 && orig.height() > requestedSize.height()) {
        target = QSize(std::max(1, (orig.width() * requestedSize.height()) / orig.height()), requestedSize.height());
    }
    return target;
}

QImage scaleIfRequested(const QImage &img, const QSize &requestedSize) {
    if (img.isNull() || !requestedSize.isValid()) return img;
    const QSize target = computeTargetSize(img.size(), requestedSize);
    if (!target.isValid() || target == img.size()) return img;
    return img.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

#ifdef Q_OS_WIN
QImage decodeWithWindowsWic(const QString &filePath, const QSize &requestedSize) {
    const HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool didInit = (hrCo == S_OK || hrCo == S_FALSE);

    QImage result;
    IWICImagingFactory *factory = nullptr;
    IWICBitmapDecoder *decoder = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICBitmapScaler *scaler = nullptr;
    IWICFormatConverter *converter = nullptr;

    const std::wstring widePath = filePath.toStdWString();
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr) && factory) {
        hr = factory->CreateDecoderFromFilename(
            widePath.c_str(), nullptr, GENERIC_READ,
            WICDecodeMetadataCacheOnDemand, &decoder);
    }
    if (SUCCEEDED(hr) && decoder) {
        hr = decoder->GetFrame(0, &frame);
    }

    IWICBitmapSource *sourceForConverter = frame;
    if (SUCCEEDED(hr) && frame) {
        UINT origW = 0, origH = 0;
        if (SUCCEEDED(frame->GetSize(&origW, &origH)) && origW > 0 && origH > 0) {
            const QSize target = computeTargetSize(QSize(static_cast<int>(origW), static_cast<int>(origH)), requestedSize);
            if (target.isValid() && (target.width() < static_cast<int>(origW) || target.height() < static_cast<int>(origH))) {
                if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) && scaler) {
                    if (SUCCEEDED(scaler->Initialize(
                            frame,
                            static_cast<UINT>(target.width()),
                            static_cast<UINT>(target.height()),
                            WICBitmapInterpolationModeFant))) {
                        sourceForConverter = scaler;
                    }
                }
            }
        }
    }

    if (SUCCEEDED(hr) && sourceForConverter) {
        hr = factory->CreateFormatConverter(&converter);
    }
    if (SUCCEEDED(hr) && converter) {
        hr = converter->Initialize(
            sourceForConverter, GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
    }
    if (SUCCEEDED(hr) && converter) {
        UINT w = 0, h = 0;
        if (SUCCEEDED(converter->GetSize(&w, &h)) && w > 0 && h > 0) {
            QImage img(static_cast<int>(w), static_cast<int>(h), QImage::Format_ARGB32);
            if (!img.isNull()) {
                const UINT stride = static_cast<UINT>(img.bytesPerLine());
                const UINT bufSize = stride * h;
                if (SUCCEEDED(converter->CopyPixels(nullptr, stride, bufSize, img.bits()))) {
                    result = std::move(img);
                }
            }
        }
    }

    if (converter) converter->Release();
    if (scaler) scaler->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (factory) factory->Release();
    if (didInit) CoUninitialize();
    return result;
}
#endif

#ifdef Q_OS_ANDROID
QImage decodeWithAndroidBitmap(const QString &filePath, const QSize &requestedSize) {
    int maxDim = 1600;
    if (requestedSize.isValid()) {
        const int req = std::max(requestedSize.width(), requestedSize.height());
        if (req > 0) maxDim = std::min(maxDim, std::max(req, 512));
    }
    QJniObject jPath = QJniObject::fromString(filePath);
    QJniObject jBytes = QJniObject::callStaticObjectMethod(
        "org/windrop/app/WinDropActivity",
        "decodeImageToPngBytes",
        "(Ljava/lang/String;I)[B",
        jPath.object<jstring>(),
        static_cast<jint>(maxDim));
    if (!jBytes.isValid()) return {};

    QJniEnvironment env;
    auto arr = jBytes.object<jbyteArray>();
    if (!arr) return {};
    const jsize len = env->GetArrayLength(arr);
    if (len <= 0) return {};

    QByteArray pngBytes(static_cast<qsizetype>(len), Qt::Uninitialized);
    env->GetByteArrayRegion(arr, 0, len, reinterpret_cast<jbyte *>(pngBytes.data()));
    QImage img;
    if (img.loadFromData(pngBytes, "PNG")) {
        return scaleIfRequested(img, requestedSize);
    }
    return {};
}
#endif

QImage decodeImageFile(const QString &path, const QSize &requestedSize) {
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        return {};
    }

    // 1. Быстрый путь Qt: определяем формат по заголовку файла + EXIF-поворот + декод сразу в нужный размер
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    if (requestedSize.isValid() && (requestedSize.width() > 0 || requestedSize.height() > 0)) {
        const QSize orig = reader.size();
        const QSize target = computeTargetSize(orig, requestedSize);
        if (target.isValid() && orig.isValid() && (target.width() < orig.width() || target.height() < orig.height())) {
            reader.setScaledSize(target);
        }
    }

    QImage img = reader.read();

    // 2. Фоллбэк на системные кодеки ОС (WebP, HEIC, AVIF, WebP с расширением .jpg и т.д.)
    if (img.isNull()) {
#ifdef Q_OS_WIN
        img = decodeWithWindowsWic(path, requestedSize);
#elif defined(Q_OS_ANDROID)
        img = decodeWithAndroidBitmap(path, requestedSize);
#endif
    }

    return img;
}

class UniversalImageResponse : public QQuickImageResponse {
public:
    explicit UniversalImageResponse(const QImage &cachedImage)
        : m_image(cachedImage)
    {
        // Уже в RAM-кэше — мгновенно завершаем ответ на следующем тике
        QMetaObject::invokeMethod(this, [this]() { emit finished(); }, Qt::QueuedConnection);
    }

    UniversalImageResponse(QString path,
                           QString cacheKey,
                           QSize requestedSize,
                           QMutex *cacheMutex,
                           QCache<QString, QImage> *cache)
        : m_path(std::move(path)),
          m_cacheKey(std::move(cacheKey)),
          m_requestedSize(requestedSize),
          m_cacheMutex(cacheMutex),
          m_cache(cache)
    {
        auto *task = new DecodeTask(this);
        task->setAutoDelete(true);
        QThreadPool::globalInstance()->start(task);
    }

    void cancel() override {
        m_cancelled.store(true, std::memory_order_relaxed);
    }

    QQuickTextureFactory *textureFactory() const override {
        if (m_image.isNull()) return nullptr;
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

private:
    class DecodeTask : public QRunnable {
    public:
        explicit DecodeTask(UniversalImageResponse *resp) : m_resp(resp) {}

        void run() override {
            if (!m_resp) return;
            if (m_resp->m_cancelled.load(std::memory_order_relaxed)) {
                emit m_resp->finished();
                return;
            }

            QImage img = decodeImageFile(m_resp->m_path, m_resp->m_requestedSize);

            if (m_resp->m_cancelled.load(std::memory_order_relaxed)) {
                emit m_resp->finished();
                return;
            }

            if (!img.isNull() && m_resp->m_cacheMutex && m_resp->m_cache) {
                const int costKb = std::max(1, static_cast<int>(img.sizeInBytes() / 1024));
                QMutexLocker lock(m_resp->m_cacheMutex);
                m_resp->m_cache->insert(m_resp->m_cacheKey, new QImage(img), costKb);
            }

            m_resp->m_image = std::move(img);
            emit m_resp->finished();
        }

    private:
        UniversalImageResponse *m_resp = nullptr;
    };

    QString m_path;
    QString m_cacheKey;
    QSize m_requestedSize;
    QMutex *m_cacheMutex = nullptr;
    QCache<QString, QImage> *m_cache = nullptr;
    std::atomic<bool> m_cancelled{false};
    QImage m_image;
};

} // namespace

UniversalImageProvider::UniversalImageProvider()
    : m_cache(48 * 1024) // 48 МБ RAM-кэш декодированных превью
{
}

QQuickImageResponse *UniversalImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    QString path = QUrl::fromPercentEncoding(id.toUtf8());
    if (path.startsWith(QStringLiteral("file://"))) {
        path = QUrl(path).toLocalFile();
    }

    const QString cacheKey = QStringLiteral("%1|%2x%3")
                                 .arg(path)
                                 .arg(requestedSize.width())
                                 .arg(requestedSize.height());

    {
        QMutexLocker lock(&m_cacheMutex);
        if (const QImage *cached = m_cache.object(cacheKey)) {
            return new UniversalImageResponse(*cached);
        }
    }

    return new UniversalImageResponse(path, cacheKey, requestedSize, &m_cacheMutex, &m_cache);
}
