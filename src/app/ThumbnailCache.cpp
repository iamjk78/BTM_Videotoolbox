#include "ThumbnailCache.hpp"
#include "MediaProbe.hpp"
#include <QFutureWatcher>
#include <QtConcurrent>

ThumbnailCache::ThumbnailCache() {
    m_pool.setMaxThreadCount(1);  // načítání miniatur nesmí zahltit procesor
}

ThumbnailCache &ThumbnailCache::instance() {
    static ThumbnailCache cache;
    return cache;
}

QImage ThumbnailCache::get(const QString &path) {
    const auto it = m_cache.constFind(path);
    if (it != m_cache.constEnd()) {
        return it.value();
    }
    if (m_pending.contains(path) || m_failed.contains(path)) {
        return {};
    }
    m_pending.insert(path);
    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, path] {
        const QImage image = watcher->result();
        watcher->deleteLater();
        m_pending.remove(path);
        if (!image.isNull()) {
            m_cache.insert(path, image);
            emit loaded(path);
        } else {
            m_failed.insert(path);
        }
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [path, stopping = &m_stopping]() {
        if (stopping->load()) return QImage();
        QString error;
        const MediaInfo info = probeMedia(path, error);
        return error.isEmpty() ? info.thumbnail : QImage();
    }));
    return {};
}
