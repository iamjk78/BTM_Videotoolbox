#pragma once

#include <QFrame>
#include <QPointer>

class MediaPoolStore;
class VideoHoverPreview;
class QListWidgetItem;
class QListWidget;
class QPushButton;
class QLineEdit;
class QLabel;

// Ohraničený blok "pool médií" na kartách záložky Tvorba obsahu: zobrazuje
// seznam zdrojových videí a obrázků ze společného MediaPoolStore (stejný
// seznam je na všech kartách). Soubory se přidávají tlačítkem nebo
// přetažením (drag and drop), odebírají tlačítkem "Odebrat vybrané". U každé
// položky je náhled a dva řádky: název, rozlišení a délka (u videa) nebo
// označení obrázku. Nedostupný soubor se zobrazí s původním popisem a
// výstražnou ikonou.
class MediaPoolWidget : public QFrame {
    Q_OBJECT

public:
    // MIME typ přetahovaný z poolu do scénáře: cesty souborů oddělené \n.
    static constexpr const char *kMediaMime = "application/x-btm-media-paths";

    MediaPoolWidget(const QString &title, MediaPoolStore *store, QWidget *parent = nullptr);

    // Zobrazí soubor v seznamu (zruší filtr, posune seznam) a označí ho; false =
    // soubor v poolu není.
    bool revealPath(const QString &path);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void onAddClicked();
    void onRemoveClicked();
    void rebuildList();
    // Překreslí jednu položku po dokončení její kontroly na pozadí.
    void updateItem(const QString &path);
    void onClearClicked();
    // Přehrávání videa v miniatuře při najetí myší.
    void startHoverPreview(QListWidgetItem *item);
    void stopHoverPreview();
    // Fulltextový filtr (skryje položky, které neodpovídají hledanému textu).
    void applyFilter();
    // Počty Pozadí (3840×2160) a Spotů (1920×1080 / 1080×1920) v liště pod poolem.
    void updateInfoBar();
    void onSortClicked();
    // Soubory přetažené v seznamu na novou pozici (viz PoolListWidget).
    void onReorder(const QStringList &paths, int row);

    MediaPoolStore *m_store;
    QListWidget *m_list = nullptr;
    QPushButton *m_removeBtn = nullptr;
    QPushButton *m_clearBtn = nullptr;
    QPushButton *m_recheckBtn = nullptr;
    QPushButton *m_sortBtn = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QLabel *m_infoBar = nullptr;
    bool m_nextSortAscending = true;  // další klik seřadí A–Z (po ručním přeřazení znovu od A–Z)
    QPointer<VideoHoverPreview> m_preview;  // vlákno se po dohrání samo smaže
    QListWidgetItem *m_previewItem = nullptr;
};
