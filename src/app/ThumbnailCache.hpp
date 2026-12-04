#pragma once

#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QString>
#include <QThreadPool>
#include <atomic>

// Sdílená paměťová cache miniatur souborů (video: první snímek, obrázek:
// zmenšený) s načítáním na pozadí v jednom vlákně. get() vrátí hotovou
// miniaturu, nebo prázdný obrázek a načítání spustí; po dokončení vyvolá
// signál loaded().
class ThumbnailCache : public QObject {
    Q_OBJECT

public:
    static ThumbnailCache &instance();

    QImage get(const QString &path);

signals:
    void loaded(const QString &path);

private:
    ThumbnailCache();
    ~ThumbnailCache() override { m_stopping = true; }

    QHash<QString, QImage> m_cache;
    QSet<QString> m_pending;
    QSet<QString> m_failed;  // soubory, které se nepodařilo načíst — nezkouší se při každém překreslení
    std::atomic<bool> m_stopping{false};  // před poolem — viz MediaPoolStore
    QThreadPool m_pool;
};
