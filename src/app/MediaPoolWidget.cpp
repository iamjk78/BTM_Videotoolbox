#include "MediaPoolWidget.hpp"
#include <QPen>
#include <QStyledItemDelegate>
#include "ImageDropWidget.hpp"
#include "MediaContextMenu.hpp"
#include "MediaPoolStore.hpp"
#include "ToolbarStyle.hpp"
#include "VideoHoverPreview.hpp"
#include "VideoPlayerWidget.hpp"
#include <QEvent>
#include <QLineEdit>
#include <functional>
#include <QHelpEvent>
#include <QToolTip>
#include <QMouseEvent>
#include <QMessageBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QMimeData>
#include <QDrag>
#include <QPainter>
#include <QTransform>
#include <cmath>
#include <QPushButton>
#include <QSettings>
#include <QUrl>
#include <QVBoxLayout>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastContentPool/directory";
constexpr int kThumbWidth = 96;
constexpr int kThumbHeight = 54;
// Čtverec pro ikonu: vejde se do něj miniatura na šířku (80×45) i otočená na výšku (45×80).
constexpr int kIconBox = 80;

// Soubory 1920×1080 px (±2 px) se v poolu zobrazují otočené o 90° po směru
// hodinových ručiček (jako Spoty ve scénáři).
bool isRotatedEntry(const MediaPoolEntry &entry) {
    return std::abs(entry.width - 1920) <= 2 && std::abs(entry.height - 1080) <= 2;
}

QImage rotatedClockwise(const QImage &image) {
    return image.transformed(QTransform().rotate(90), Qt::SmoothTransformation);
}
constexpr int kPathRole = Qt::UserRole;

// Seznam, ze kterého jde přetahovat soubory do scénáře (MediaPoolWidget::kMediaMime).
class PoolListWidget : public QListWidget {
public:
    using QListWidget::QListWidget;

    // Volá se po přetažení souborů v seznamu na novou pozici (cesty, řádek před který se vloží).
    std::function<void(const QStringList &, int)> onReorder;

protected:
    // Jen kopírování: s akcí Move (Shift/Cmd při tažení) by Qt po dropu odstranil označené
    // řádky ze seznamu, ale ne z MediaPoolStore — seznam by se rozešel s uloženými daty.
    Qt::DropActions supportedDropActions() const override { return Qt::CopyAction; }

    // Přeřazení tažením uvnitř seznamu: vlastní obsluha (pozice se řídí uložením
    // v MediaPoolStore, ne modelem seznamu). Jiné přetažení (soubory z Finderu)
    // se nechá propadnout na rodiče.
    bool isInternalDrag(const QDropEvent *e) const {
        return e->source() == this && e->mimeData()->hasFormat(MediaPoolWidget::kMediaMime);
    }
    // Řádek, před který se vloží přetažená položka, a y souřadnice čáry.
    int dropRow(const QPoint &pos, int *lineY) const {
        const QListWidgetItem *item = itemAt(pos);
        if (!item) {
            // Pod poslední viditelnou položkou = na konec.
            int last = -1;
            for (int i = count() - 1; i >= 0; --i) if (!this->item(i)->isHidden()) { last = i; break; }
            if (lineY) *lineY = last >= 0 ? visualItemRect(this->item(last)).bottom() : 0;
            return count();
        }
        const QRect rect = visualItemRect(item);
        const bool after = pos.y() >= rect.center().y();
        if (lineY) *lineY = after ? rect.bottom() : rect.top();
        return row(item) + (after ? 1 : 0);
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (isInternalDrag(e)) e->acceptProposedAction(); else e->ignore();
    }
    void dragMoveEvent(QDragMoveEvent *e) override {
        if (!isInternalDrag(e)) { e->ignore(); return; }
        dropRow(e->position().toPoint(), &m_lineY);
        viewport()->update();
        e->acceptProposedAction();
    }
    void dragLeaveEvent(QDragLeaveEvent *) override { m_lineY = -1; viewport()->update(); }
    void dropEvent(QDropEvent *e) override {
        if (!isInternalDrag(e)) { e->ignore(); return; }
        const int row = dropRow(e->position().toPoint(), nullptr);
        const QStringList paths = QString::fromUtf8(e->mimeData()->data(MediaPoolWidget::kMediaMime))
            .split('\n', Qt::SkipEmptyParts);
        m_lineY = -1;
        viewport()->update();
        e->acceptProposedAction();
        if (onReorder) onReorder(paths, row);
    }
    void paintEvent(QPaintEvent *e) override {
        QListWidget::paintEvent(e);
        if (m_lineY >= 0) {
            QPainter p(viewport());
            p.setPen(QPen(QColor("#2f78d6"), 3));
            p.drawLine(0, m_lineY, viewport()->width(), m_lineY);
        }
    }

    // Tooltip jen nad textem položky a jen s názvem souboru (bez cesty) —
    // nad miniaturou by překrýval přehrávaný náhled.
    bool viewportEvent(QEvent *event) override {
        if (event->type() == QEvent::ToolTip) {
            const auto *help = static_cast<QHelpEvent *>(event);
            const QListWidgetItem *item = itemAt(help->pos());
            const QRect rect = item ? visualItemRect(item) : QRect();
            // Text začíná za ikonou (šířka ikony + okraj).
            if (item && help->pos().x() > rect.left() + iconSize().width() + 8) {
                QToolTip::showText(help->globalPos(),
                                   QFileInfo(item->data(kPathRole).toString()).fileName(), viewport());
            } else {
                QToolTip::hideText();
            }
            return true;
        }
        return QListWidget::viewportEvent(event);
    }

    QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override {
        auto mime = new QMimeData;
        QStringList paths;
        for (const QListWidgetItem *item : items) {
            paths << item->data(kPathRole).toString();
        }
        mime->setData(MediaPoolWidget::kMediaMime, paths.join('\n').toUtf8());
        return mime;
    }

private:
    int m_lineY = -1;  // poloha modré čáry při přeřazování (-1 = žádná)
};

bool isSupportedFile(const QString &path) {
    return VideoPlayerWidget::isVideoFile(path) || ImageDropWidget::isImageFile(path);
}

// Ikona vždy stejně velká (čtverec kIconBox, průhledné okolí) — jinak by se při
// přehrávání náhledu (snímky jiné velikosti) položka v seznamu posouvala.
QPixmap iconPixmap(const QImage &image) {
    constexpr int kScale = 2;  // ostrost na Retina displejích
    QPixmap pixmap(kIconBox * kScale, kIconBox * kScale);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(kScale);
    if (!image.isNull()) {
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QSize size = image.size().scaled(kIconBox * kScale, kIconBox * kScale, Qt::KeepAspectRatio);
        const QRect target(QPoint((kIconBox * kScale - size.width()) / 2, (kIconBox * kScale - size.height()) / 2), size);
        // Kreslení v logických souřadnicích (DPR 2): přepočet zpět.
        p.drawImage(QRectF(target.x() / double(kScale), target.y() / double(kScale),
                           size.width() / double(kScale), size.height() / double(kScale)), image);
    }
    return pixmap;
}

// Náhrada náhledu: soubor se kontroluje ("…") nebo je nedostupný ("⚠").
QPixmap statusPlaceholder(const QString &symbol, const QString &color) {
    constexpr int kScale = 2;
    QPixmap pixmap(kIconBox * kScale, kIconBox * kScale);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(kScale);
    QPainter p(&pixmap);
    const QRect box(0, kIconBox / 2 - kThumbHeight * 4 / 5 / 2, kIconBox, kThumbHeight * 4 / 5);
    p.fillRect(box, QColor("#e6e7ea"));
    p.setPen(QColor(color));
    QFont font = p.font();
    font.setPointSize(18);
    p.setFont(font);
    p.drawText(box, Qt::AlignCenter, symbol);
    return pixmap;
}
}

namespace {
// Označená položka: tmavě modrý rámeček a tučný název, podbarvení zůstává původní.
class SelectionFrameDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const bool selected = option.state & QStyle::State_Selected;
        QStyleOptionViewItem opt = option;
        opt.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus);
        if (selected) opt.font.setBold(true);
        QStyledItemDelegate::paint(painter, opt, index);
        if (selected) {
            painter->save();
            painter->setPen(QPen(QColor("#1b3f8f"), 2));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(option.rect.adjusted(1, 1, -1, -1));
            painter->restore();
        }
    }
};
}

MediaPoolWidget::MediaPoolWidget(const QString &title, MediaPoolStore *store, QWidget *parent)
    : QFrame(parent), m_store(store)
{
    setAcceptDrops(true);
    setFrameShape(QFrame::StyledPanel);
    setStyleSheet("MediaPoolWidget { border: 1px solid #d7d9dd; border-radius: 8px; background: #fafafb; }");

    using namespace ToolbarStyle;

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);

    auto titleLabel = new QLabel(title, this);
    titleLabel->setStyleSheet("font-size: 12px; font-weight: 600; background: transparent;");
    titleLabel->setWordWrap(true);
    layout->addWidget(titleLabel);

    // Vyprázdnění celého poolu (scénář zůstává beze změny).
    m_clearBtn = new QPushButton("🗑 Vyprázdnit pool", this);
    m_clearBtn->setStyleSheet(compactBtnStyle);
    auto clearRow = new QHBoxLayout();
    clearRow->addWidget(m_clearBtn);
    m_recheckBtn = new QPushButton("🔄 Zkontrolovat znovu", this);
    m_recheckBtn->setStyleSheet(compactBtnStyle);
    m_recheckBtn->setToolTip("Znovu zkusí otevřít nedostupné soubory; soubory uložené jen na OneDrive se stáhnou.");
    clearRow->addWidget(m_recheckBtn);
    clearRow->addStretch();
    layout->addLayout(clearRow);

    // Hledání a řazení nad seznamem.
    auto searchRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Hledat v poolu…");
    m_searchEdit->setClearButtonEnabled(true);
    m_sortBtn = new QPushButton("⇅ A–Z", this);
    m_sortBtn->setStyleSheet(compactBtnStyle);
    m_sortBtn->setToolTip("Seřadit podle názvu (další kliknutí obrátí pořadí)");
    searchRow->addWidget(m_searchEdit, 1);
    searchRow->addWidget(m_sortBtn);
    layout->addLayout(searchRow);

    auto *poolList = new PoolListWidget(this);
    poolList->onReorder = [this](const QStringList &paths, int row) { onReorder(paths, row); };
    m_list = poolList;
    m_list->setDragEnabled(true);
    m_list->setDragDropMode(QAbstractItemView::DragDrop);
    m_list->setDefaultDropAction(Qt::CopyAction);
    m_list->setIconSize(QSize(kIconBox, kIconBox));
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setItemDelegate(new SelectionFrameDelegate(m_list));
    m_list->setWordWrap(false);
    // Dlouhý název se zkrátí uprostřed místo vodorovného posuvníku.
    m_list->setTextElideMode(Qt::ElideMiddle);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setAcceptDrops(true);  // přeřazení uvnitř seznamu; soubory z Finderu řeší celý blok
    m_list->setMinimumHeight(220);
    layout->addWidget(m_list, 1);

    auto hint = new QLabel("Přetáhněte sem videa nebo obrázky", this);
    hint->setStyleSheet("color: #9a9da3; font-size: 11px; background: transparent;");
    layout->addWidget(hint);

    auto buttons = new QHBoxLayout();
    auto addBtn = new QPushButton("➕ Přidat", this);
    addBtn->setStyleSheet(compactBtnStyle);
    m_removeBtn = new QPushButton("🗑 Odebrat vybrané", this);
    m_removeBtn->setStyleSheet(compactBtnStyle);
    m_removeBtn->setEnabled(false);
    buttons->addWidget(addBtn);
    buttons->addWidget(m_removeBtn);
    buttons->addStretch();
    layout->addLayout(buttons);

    // Úzká lišta s počty souborů podle rozlišení.
    m_infoBar = new QLabel(this);
    m_infoBar->setStyleSheet("background: #eef0f3; border-radius: 4px; padding: 3px 8px; color: #4b5260; font-size: 11px;");
    layout->addWidget(m_infoBar);

    connect(addBtn, &QPushButton::clicked, this, &MediaPoolWidget::onAddClicked);
    connect(m_removeBtn, &QPushButton::clicked, this, &MediaPoolWidget::onRemoveClicked);
    connect(m_list, &QListWidget::itemSelectionChanged, this, [this] {
        m_removeBtn->setEnabled(!m_list->selectedItems().isEmpty());
    });
    connect(m_clearBtn, &QPushButton::clicked, this, &MediaPoolWidget::onClearClicked);
    connect(m_recheckBtn, &QPushButton::clicked, m_store, &MediaPoolStore::recheckMissing);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &MediaPoolWidget::applyFilter);
    connect(m_sortBtn, &QPushButton::clicked, this, &MediaPoolWidget::onSortClicked);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (const QListWidgetItem *item = m_list->itemAt(pos)) {
            showMediaContextMenu(m_list->viewport()->mapToGlobal(pos), item->data(kPathRole).toString());
        }
    });
    m_list->setMouseTracking(true);
    m_list->viewport()->setMouseTracking(true);
    m_list->viewport()->installEventFilter(this);
    connect(m_store, &MediaPoolStore::changed, this, &MediaPoolWidget::rebuildList);
    connect(m_store, &MediaPoolStore::entryUpdated, this, &MediaPoolWidget::updateItem);

    rebuildList();
}

namespace {
// Zobrazení položky podle stavu: načítá se / nedostupná / v pořádku.
void applyEntry(QListWidgetItem *item, const MediaPoolEntry &entry) {
    item->setText(entry.summary);
    item->setData(kPathRole, entry.path);
    if (entry.loading) {
        item->setIcon(QIcon(statusPlaceholder("…", "#9a9da3")));
        item->setForeground(QColor("#9a9da3"));
        item->setToolTip("Kontroluje se — soubor uložený jen v cloudu (OneDrive) se nejdřív stáhne.");
    } else if (entry.missing) {
        item->setIcon(QIcon(statusPlaceholder("⚠", "#c0392b")));
        item->setForeground(QColor("#c0392b"));
        QString tip = entry.error.isEmpty() ? QString("Soubor není dostupný.")
                                            : QString("Soubor není dostupný: %1").arg(entry.error);
        if (entry.permissionDenied) {
            tip += "\n" + MediaPoolStore::permissionHint();
        }
        item->setToolTip(tip);
    } else {
        item->setIcon(QIcon(iconPixmap(
            isRotatedEntry(entry) ? rotatedClockwise(entry.thumbnail) : entry.thumbnail)));
        item->setForeground(QBrush());
        // Bez tooltipu: překrýval by miniaturu přehrávanou po najetí myší.
        item->setToolTip(QString());
    }
}
}

void MediaPoolWidget::rebuildList() {
    stopHoverPreview();
    m_list->clear();
    for (const MediaPoolEntry &entry : m_store->entries()) {
        auto item = new QListWidgetItem;
        applyEntry(item, entry);
        m_list->addItem(item);
    }
    m_clearBtn->setEnabled(!m_store->entries().empty());
    applyFilter();
    updateInfoBar();
}

bool MediaPoolWidget::revealPath(const QString &path) {
    for (int row = 0; row < m_list->count(); ++row) {
        QListWidgetItem *item = m_list->item(row);
        if (item->data(kPathRole).toString() != path) continue;
        if (item->isHidden()) m_searchEdit->clear();  // změna textu přefiltruje seznam
        m_list->clearSelection();
        m_list->setCurrentItem(item);
        item->setSelected(true);
        m_list->scrollToItem(item, QAbstractItemView::PositionAtTop);
        return true;
    }
    return false;
}

void MediaPoolWidget::applyFilter() {
    const QStringList words = m_searchEdit->text().toLower().split(' ', Qt::SkipEmptyParts);
    const auto &entries = m_store->entries();
    for (int row = 0; row < m_list->count() && row < static_cast<int>(entries.size()); ++row) {
        // Fulltext: všechna slova musí být v názvu, popisku (rozlišení, délka) nebo cestě.
        const MediaPoolEntry &e = entries[static_cast<size_t>(row)];
        const QString haystack = (e.summary + " " + e.path).toLower();
        bool match = true;
        for (const QString &word : words) {
            if (!haystack.contains(word)) { match = false; break; }
        }
        m_list->item(row)->setHidden(!match);
    }
}

void MediaPoolWidget::updateInfoBar() {
    int backgrounds = 0;
    int spots = 0;
    for (const MediaPoolEntry &e : m_store->entries()) {
        if (e.width == 3840 && e.height == 2160) {
            ++backgrounds;
        } else if ((std::abs(e.width - 1920) <= 2 && std::abs(e.height - 1080) <= 2) ||
                   (std::abs(e.width - 1080) <= 2 && std::abs(e.height - 1920) <= 2)) {
            ++spots;
        }
    }
    m_infoBar->setText(QString("Pozadí: <b>%1</b> &nbsp;/&nbsp; Spotů: <b>%2</b>").arg(backgrounds).arg(spots));
}

void MediaPoolWidget::onSortClicked() {
    m_store->sortByName(m_nextSortAscending);
    m_nextSortAscending = !m_nextSortAscending;
    m_sortBtn->setText(m_nextSortAscending ? "⇅ A–Z" : "⇅ Z–A");  // text ukazuje, co udělá další klik
}

void MediaPoolWidget::onReorder(const QStringList &paths, int row) {
    // Ručním přeřazením se řazení "resetuje": další klik zase začne od A–Z.
    m_nextSortAscending = true;
    m_sortBtn->setText("⇅ A–Z");
    m_store->moveEntries(paths, row);
}

void MediaPoolWidget::updateItem(const QString &path) {
    const auto &entries = m_store->entries();
    for (int row = 0; row < m_list->count() && row < static_cast<int>(entries.size()); ++row) {
        if (m_list->item(row)->data(kPathRole).toString() == path) {
            applyEntry(m_list->item(row), entries[static_cast<size_t>(row)]);
            updateInfoBar();  // rozlišení se po kontrole mohlo změnit oproti uloženému
            return;
        }
    }
}

void MediaPoolWidget::dragEnterEvent(QDragEnterEvent *event) {
    if (!event->mimeData()->hasUrls()) {
        return;
    }
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && isSupportedFile(url.toLocalFile())) {
            event->acceptProposedAction();
            return;
        }
    }
}

void MediaPoolWidget::dropEvent(QDropEvent *event) {
    QStringList paths;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && isSupportedFile(url.toLocalFile())) {
            paths << url.toLocalFile();
        }
    }
    if (paths.isEmpty()) {
        return;
    }
    event->acceptProposedAction();
    m_store->addFiles(paths, this);
}

void MediaPoolWidget::onAddClicked() {
    QStringList imageGlobs;
    for (const QByteArray &fmt : QImageReader::supportedImageFormats()) {
        imageGlobs << "*." + QString::fromLatin1(fmt);
    }
    const QString filter = QString("Obrázky a videa (%1 *.mp4 *.mkv *.avi *.webm *.mov *.m4v *.mpg *.mpeg *.wmv *.flv);;Všechny (*)")
        .arg(imageGlobs.join(' '));
    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();
    // parent = nullptr — stejné odůvodnění jako u ostatních karet (nativní
    // panel bez rodiče obchází krátkou "dead zone" po zavření sheetu).
    const QStringList files = QFileDialog::getOpenFileNames(nullptr, "Přidat videa nebo obrázky", startDir, filter);
    if (files.isEmpty()) {
        return;
    }
    QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(files.first()).absolutePath());
    m_store->addFiles(files, this);
}

void MediaPoolWidget::onRemoveClicked() {
    QStringList paths;
    for (QListWidgetItem *item : m_list->selectedItems()) {
        paths << item->data(kPathRole).toString();
    }
    m_store->removePaths(paths);
}

void MediaPoolWidget::onClearClicked() {
    const size_t count = m_store->entries().size();
    if (count == 0) {
        return;
    }
    const auto answer = QMessageBox::question(this, "Vyprázdnit pool",
        QString("Opravdu odebrat všech %1 souborů z poolu médií? Soubory na disku ani scénář se nezmění.")
            .arg(count));
    if (answer == QMessageBox::Yes) {
        m_store->clear();
    }
}

bool MediaPoolWidget::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_list->viewport()) {
        if (event->type() == QEvent::MouseButtonPress) {
            stopHoverPreview();  // před tažením se přehrávání zastaví
        } else if (event->type() == QEvent::MouseMove) {
            auto *item = m_list->itemAt(static_cast<QMouseEvent *>(event)->position().toPoint());
            if (item != m_previewItem) {
                stopHoverPreview();
                if (item) startHoverPreview(item);
            }
        } else if (event->type() == QEvent::Leave) {
            stopHoverPreview();
        }
    }
    return QFrame::eventFilter(watched, event);
}

void MediaPoolWidget::startHoverPreview(QListWidgetItem *item) {
    const MediaPoolEntry *entry = m_store->find(item->data(kPathRole).toString());
    if (!entry || !entry->isVideo || entry->loading || entry->missing) {
        return;
    }
    m_previewItem = item;
    // Snímky v poměru stran videa, vepsané do rámečku ikony (na výšku se nenatáhnou).
    QSize frameSize(kThumbWidth, kThumbHeight);
    if (entry->width > 0 && entry->height > 0) {
        frameSize = QSize(entry->width, entry->height).scaled(kThumbWidth, kThumbWidth, Qt::KeepAspectRatio);
        frameSize = QSize(std::max(2, frameSize.width() & ~1), std::max(2, frameSize.height() & ~1));
    }
    m_preview = new VideoHoverPreview(entry->path, frameSize);
    const bool rotate = isRotatedEntry(*entry);
    connect(m_preview, &VideoHoverPreview::frameReady, this, [this, item, rotate](const QImage &frame) {
        if (item == m_previewItem) {
            item->setIcon(QIcon(iconPixmap(rotate ? rotatedClockwise(frame) : frame)));
        }
    });
    connect(m_preview, &QThread::finished, m_preview, &QObject::deleteLater);
    m_preview->start();
}

void MediaPoolWidget::stopHoverPreview() {
    if (m_preview) {
        m_preview->disconnect(this);
        m_preview->stop();  // vlákno doběhne samo a smaže se (deleteLater při finished)
        m_preview.clear();
    }
    if (m_previewItem) {
        // Zpět statická miniatura.
        const MediaPoolEntry *entry = m_store->find(m_previewItem->data(kPathRole).toString());
        if (entry) applyEntry(m_previewItem, *entry);
        m_previewItem = nullptr;
    }
}
