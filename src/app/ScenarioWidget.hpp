#pragma once

#include <QFrame>
#include <QJsonArray>
#include <QHash>
#include <QImage>
#include <QString>
#include <QThreadPool>
#include <atomic>
#include <vector>

class MediaPoolStore;
class QPushButton;
class QVBoxLayout;

// Scénář (playlist) výsledného videa na kartách záložky Tvorba obsahu.
//
// Skládá se z BLOKŮ. Každý blok má jedno "Pozadí" (3840×2160 px; video trvá
// svou délku, obrázek 10 s) a k němu "Spoty" (popředí), které se na pozadí
// přehrávají postupně za sebou. Součet délek Spotů se musí vejít do délky
// Pozadí. Elementy se zobrazují jako miniatury; videa se po najetí myší
// přehrají. Soubory se přetahují z poolu médií — na prázdné místo (přidání)
// nebo na existující miniaturu (nahrazení); Spoty jde přetažením přeřadit.
// Scénář je na poolu nezávislý (drží vlastní cesty a miniatury) a pamatuje se
// mezi spuštěními appky.
// Údaje o souboru ve scénáři pro čtení zvenčí (karta Kontrola).
struct ScenarioItemInfo {
    QString path;
    qint64 durationMs = 0;  // použitá délka (po případném zkrácení)
    int width = 0;
    int height = 0;
    bool isVideo = false;
};
struct ScenarioBlockInfo {
    bool hasBackground = false;
    ScenarioItemInfo background;
    std::vector<ScenarioItemInfo> spots;
};

class ScenarioWidget : public QFrame {
    Q_OBJECT

public:
    // `settingsKey` — klíč v QSettings, pod kterým se scénář pamatuje.
    ScenarioWidget(const QString &title, MediaPoolStore *pool, const QString &settingsKey,
                   QWidget *parent = nullptr);
    ~ScenarioWidget() override { m_stopping = true; }

    // Vypne vkládání Spotů (karta Center — tam se Spoty nikdy nevkládají).
    void setSpotsEnabled(bool enabled);

    // Aktuální stav scénáře (jen pro čtení).
    std::vector<ScenarioBlockInfo> snapshot() const;

    // Uložení/načtení scénáře do souboru s nastavením Tvorby obsahu; načtení
    // scénář nahradí.
    // Prázdný řetězec = soubor je v pořádku; jinak popis chyby. fromJson se smí volat
    // jen po úspěšné validaci.
    static QString validateJson(const QJsonArray &blocks);
    QJsonArray toJson() const;
    void fromJson(const QJsonArray &blocks);

    // MIME typ přetahovaného Spotu uvnitř scénáře: "blok:index".
    static constexpr const char *kSpotMime = "application/x-btm-scenario-spot";
    // MIME typ přetahovaného bloku: "klíč scénáře:index".
    static constexpr const char *kBlockMime = "application/x-btm-scenario-block";

signals:
    // Scénář se změnil (uložen) — karta Kontrola se překreslí.
    void changed();

protected:
    void showEvent(QShowEvent *event) override;

private:
    struct Item {
        QString path;
        qint64 durationMs = 0;        // použitá délka (po případném zkrácení)
        qint64 sourceDurationMs = 0;  // skutečná délka souboru
        int width = 0;
        int height = 0;
        bool isVideo = false;
    };
    struct Block {
        bool hasBackground = false;
        Item background;
        std::vector<Item> spots;
    };

    // UI
    void rebuildUi();
    QWidget *createBlockWidget(int blockIndex);
    QImage thumbnailFor(const QString &path);

    // Model
    bool setBackground(int block, const QString &path);
    bool addSpot(int block, const QString &path);
    bool replaceSpot(int block, int index, const QString &path);
    void moveSpot(int block, int from, int to);
    void removeSpot(int block, int index);
    void removeBackground(int block);
    // Zkrátí pozadí (index < 0) nebo Spot na prvních 10 s dalšího zpracování.
    void trimToTenSeconds(int block, int spotIndex);
    void addBlockAfter(int block);
    void copyBlock(int block);                 // kopie se vloží hned pod zdrojový blok
    void moveBlock(int from, int insertBefore);  // přesun tažením za úchyt bloku
    void removeBlock(int block);
    void resetAll();
    qint64 usedMs(const Block &block) const;
    QString backgroundLetter(int block) const;
    // Údaje o souboru z poolu přetaženého do scénáře; při chybě ukáže hlášku.
    bool entryFromPool(const QString &path, Item &item);
    // Spot smí mít jen 1920×1080 nebo 1080×1920 (±2 px); jinak ukáže hlášku.
    bool checkSpotResolution(const Item &item);

    void load();
    void save();
    void loadThumbnailsAsync();

    MediaPoolStore *m_pool;
    QString m_settingsKey;
    std::vector<Block> m_blocks;

    QVBoxLayout *m_blocksLayout = nullptr;
    QWidget *m_blocksContainer = nullptr;
    QHash<QString, QImage> m_thumbnails;
    std::atomic<bool> m_stopping{false};  // před poolem — viz MediaPoolStore
    QThreadPool m_thumbPool;
    bool m_thumbsRequested = false;
    bool m_spotsEnabled = true;
};
