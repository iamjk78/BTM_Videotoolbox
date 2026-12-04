#include "ScenarioWidget.hpp"
#include "MediaContextMenu.hpp"
#include "MediaPoolStore.hpp"
#include "MediaPoolWidget.hpp"
#include "MediaProbe.hpp"
#include "ToolbarStyle.hpp"
#include "VideoHoverPreview.hpp"
#include <QContextMenuEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QEnterEvent>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QTransform>
#include <QToolTip>
#include <QHelpEvent>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <algorithm>

namespace {
// Pozadí vždy 3840×2160 px.
constexpr int kBackgroundWidth = 3840;
constexpr int kBackgroundHeight = 2160;

// Velikost miniatury elementu v bloku.
constexpr int kThumbW = 150;
constexpr int kThumbH = 84;
constexpr int kSpotColumns = 3;
// Polovina původní šířky buňky Spotu (118 px) — určuje, kde je miniatura ve sloupci.
constexpr int kSpotAnchorHalf = 59;

// Zkrácení na 10 s: "už má 10 s" = nejvýše 10,1 s.
constexpr qint64 kTrimDurationMs = 10'000;
constexpr qint64 kTrimTolerance = 100;

// Spot musí být 1920×1080 (na šířku) nebo 1080×1920 (na výšku), ±2 px.
constexpr int kSpotTolerance = 2;
bool nearSize(int actual, int expected) { return std::abs(actual - expected) <= kSpotTolerance; }
bool isLandscapeSpot(int w, int h) { return nearSize(w, 1920) && nearSize(h, 1080); }
bool isPortraitSpot(int w, int h) { return nearSize(w, 1080) && nearSize(h, 1920); }

const QColor kBackgroundColor("#7a8aa6");
const QColor kSpotColors[] = {QColor("#3d7a4a"), QColor("#2d5a8c"), QColor("#8a6a2a"),
                              QColor("#7a2a3d"), QColor("#5a4a9a"), QColor("#2a7a7a")};

// Miniatura elementu (Pozadí nebo Spot): obrázek, délka, ✕. Po najetí myší se
// video přehraje; Spot jde chytit a přetáhnout (přeřazení); přijímá drop z
// poolu (nahrazení) a — u Spotu — jiného Spotu téhož bloku (přeřazení).
class ElementThumb : public QFrame {
    Q_OBJECT
public:
    // `rotate` — miniatura se otočí o 90° po směru hodinových ručiček (spot na šířku);
    // `canTrim` — volba "Zkrátit na 10 sekund" v kontextovém menu je aktivní.
    ElementThumb(const QString &path, qint64 durationMs, bool isVideo, const QImage &thumbnail,
                 bool draggable, int block, int index, bool rotate, bool portrait, bool canTrim,
                 QWidget *parent)
        : QFrame(parent), m_path(path), m_durationMs(durationMs), m_isVideo(isVideo),
          m_thumbnail(thumbnail), m_draggable(draggable), m_block(block), m_index(index),
          m_rotate(rotate), m_canTrim(canTrim),
          // Spoty se zobrazují na výšku (9:16); pozadí na šířku (16:9).
          m_tw(portrait ? kThumbH : kThumbW), m_th(portrait ? kThumbW : kThumbH)
    {
        m_expand = portrait;
        if (portrait) {
            // Spot: buňka se roztáhne na šířku sloupce v ploše Spotů (miniatura vlevo),
            // ať má název (jeden řádek) co nejvíc místa.
            setFixedHeight(m_th + 18);
            setMinimumWidth(m_tw);
            setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        } else {
            setFixedSize(m_tw, m_th + 18);
        }
        setAcceptDrops(true);
        m_removeButton = new QToolButton(this);
        auto *x = m_removeButton;
        x->setText("✕");
        x->setStyleSheet("QToolButton { background: rgba(0,0,0,150); color: white; border: none; "
                         "border-radius: 8px; font-size: 10px; } QToolButton:hover { background: rgba(192,57,43,220); }");
        x->setFixedSize(16, 16);
        x->move(m_tw - 19, 3);  // u Spotu se při změně velikosti přesune za miniaturu (viz resizeEvent)
        x->setToolTip("Odebrat");
        connect(x, &QToolButton::clicked, this, &ElementThumb::removeRequested);
    }
    ~ElementThumb() override { stopPreview(); }

signals:
    void removeRequested();
    void trimRequested();
    // Soubor z poolu pustěný na miniaturu = nahrazení; vedle miniatury v buňce = přidání dalšího.
    void poolDropped(const QStringList &paths);
    void poolAppended(const QStringList &paths);
    void spotDropped(int fromBlock, int fromIndex);

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.translate(m_offsetX, 0);  // miniatura je v buňce posunutá (viz resizeEvent)
        const QRect thumbRect(0, 0, m_tw, m_th);
        p.fillRect(thumbRect, QColor("#1a1a1a"));
        QImage img = m_frame.isNull() ? m_thumbnail : m_frame;
        if (!img.isNull() && m_rotate) {
            img = img.transformed(QTransform().rotate(90), Qt::SmoothTransformation);
        }
        if (!img.isNull()) {
            QSize s = img.size().scaled(thumbRect.size(), Qt::KeepAspectRatio);
            QRect target(QPoint(0, 0), s);
            target.moveCenter(thumbRect.center());
            p.drawImage(target, img);
        } else {
            p.setPen(QColor("#9a9da3"));
            p.drawText(thumbRect, Qt::AlignCenter, "…");
        }
        // Odznak s délkou vpravo dole.
        const QString dur = formatSeconds(m_durationMs) + " s";
        const QFontMetrics fm(p.font());
        QRect badge(0, 0, fm.horizontalAdvance(dur) + 10, fm.height() + 2);
        badge.moveBottomRight(thumbRect.bottomRight() - QPoint(3, 3));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 165));
        p.drawRoundedRect(badge, 4, 4);
        p.setPen(Qt::white);
        p.drawText(badge, Qt::AlignCenter, dur);
        // Název pod miniaturou.
        p.setPen(QColor("#6b7280"));
        QFont f = p.font();
        f.setPointSize(f.pointSize() - 1);
        p.setFont(f);
        // Název na jeden řádek, vystředěný pod miniaturou (střed názvu = střed miniatury);
        // šířka je omezená symetricky, ať název nepřeteče přes okraj buňky.
        const QString name = QFileInfo(m_path).fileName();
        const int center = m_tw / 2;
        const int room = std::max(m_tw, 2 * std::min(center + m_offsetX, width() - m_offsetX - center) - 4);
        p.drawText(QRect(center - room / 2, m_th + 2, room, 14), Qt::AlignHCenter | Qt::AlignVCenter,
                   QFontMetrics(f).elidedText(name, Qt::ElideMiddle, room));
        if (m_dropActive) {
            p.setPen(QPen(QColor("#2f6fb3"), 3));
            p.setBrush(Qt::NoBrush);
            p.drawRect(thumbRect.adjusted(1, 1, -2, -2));
        }
    }
    // Tooltip jen nad názvem pod miniaturou, a jen se jménem souboru (bez cesty) —
    // nad samotnou miniaturou by překrýval přehrávaný náhled.
    bool event(QEvent *e) override {
        if (e->type() == QEvent::ToolTip) {
            const auto *help = static_cast<QHelpEvent *>(e);
            if (help->pos().y() >= m_th) {
                QToolTip::showText(help->globalPos(), QFileInfo(m_path).fileName(), this);
            } else {
                QToolTip::hideText();
            }
            return true;
        }
        return QFrame::event(e);
    }
    void contextMenuEvent(QContextMenuEvent *e) override {
        stopPreview();
        showMediaContextMenu(e->globalPos(), m_path, [this] { emit trimRequested(); }, m_canTrim);
    }
    void resizeEvent(QResizeEvent *e) override {
        QFrame::resizeEvent(e);
        if (m_expand) {
            // Miniatura Spotu je ve sloupci tam, kde bývala u buňky pevné šířky 118 px
            // vystředěné ve sloupci; buňka je teď širší, aby se do názvu vešlo víc znaků.
            m_offsetX = std::max(0, width() / 2 - kSpotAnchorHalf);
            m_removeButton->move(m_offsetX + m_tw - 19, 3);
        }
    }
    void enterEvent(QEnterEvent *) override { startPreview(); }
    void leaveEvent(QEvent *) override { stopPreview(); }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) m_pressPos = e->position().toPoint();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!m_draggable || !(e->buttons() & Qt::LeftButton)) return;
        if ((e->position().toPoint() - m_pressPos).manhattanLength() < 8) return;
        stopPreview();
        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        mime->setData(ScenarioWidget::kSpotMime, QString("%1:%2").arg(m_block).arg(m_index).toUtf8());
        drag->setMimeData(mime);
        drag->setPixmap(grab(QRect(0, 0, m_tw, m_th)).scaled(m_tw / 2, m_th / 2));
        drag->exec(Qt::MoveAction);
    }
    // Zvýraznění jen nad samotnou miniaturou (cíl nahrazení); buňka Spotu je širší.
    bool overThumb(const QPointF &pos) const { return QRect(m_offsetX, 0, m_tw, m_th).contains(pos.toPoint()); }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (accepts(e->mimeData())) {
            m_dropActive = overThumb(e->position()) || !e->mimeData()->hasFormat(MediaPoolWidget::kMediaMime);
            update();
            e->acceptProposedAction();
        }
    }
    void dragMoveEvent(QDragMoveEvent *e) override {
        const bool active = overThumb(e->position()) || !e->mimeData()->hasFormat(MediaPoolWidget::kMediaMime);
        if (active != m_dropActive) { m_dropActive = active; update(); }
        e->acceptProposedAction();
    }
    void dragLeaveEvent(QDragLeaveEvent *) override { m_dropActive = false; update(); }
    void dropEvent(QDropEvent *e) override {
        m_dropActive = false;
        update();
        if (e->mimeData()->hasFormat(MediaPoolWidget::kMediaMime)) {
            e->acceptProposedAction();
            const QStringList paths = QString::fromUtf8(e->mimeData()->data(MediaPoolWidget::kMediaMime))
                                          .split('\n', Qt::SkipEmptyParts);
            // Na miniaturu = nahradit; vedle ní v buňce = přidat další Spot.
            if (overThumb(e->position())) emit poolDropped(paths); else emit poolAppended(paths);
        } else if (e->mimeData()->hasFormat(ScenarioWidget::kSpotMime) && m_draggable) {
            e->acceptProposedAction();
            const QStringList parts = QString::fromUtf8(e->mimeData()->data(ScenarioWidget::kSpotMime)).split(':');
            if (parts.size() == 2) emit spotDropped(parts[0].toInt(), parts[1].toInt());
        }
    }

private:
    bool accepts(const QMimeData *mime) const {
        return mime->hasFormat(MediaPoolWidget::kMediaMime) ||
               (m_draggable && mime->hasFormat(ScenarioWidget::kSpotMime));
    }
    void startPreview() {
        if (!m_isVideo || m_preview || !QFileInfo::exists(m_path)) return;
        // Snímky se dekódují v poměru zdroje (spot na šířku se pak otočí při kreslení).
        const QSize frameSize = m_rotate ? QSize(kThumbW, kThumbH) : QSize(m_tw, m_th);
        m_preview = new VideoHoverPreview(m_path, frameSize);
        connect(m_preview, &VideoHoverPreview::frameReady, this, [this](const QImage &f) {
            m_frame = f;
            update();
        });
        connect(m_preview, &QThread::finished, m_preview, &QObject::deleteLater);
        m_preview->start();
    }
    void stopPreview() {
        if (m_preview) {
            m_preview->disconnect(this);
            m_preview->stop();
            m_preview.clear();
        }
        if (!m_frame.isNull()) {
            m_frame = QImage();
            update();
        }
    }

    QString m_path;
    qint64 m_durationMs;
    bool m_isVideo;
    QImage m_thumbnail;
    QImage m_frame;
    bool m_draggable;
    int m_block;
    int m_index;
    bool m_rotate;
    bool m_canTrim;
    int m_tw;
    int m_th;
    bool m_expand = false;
    int m_offsetX = 0;  // vodorovný posun miniatury v buňce
    QToolButton *m_removeButton = nullptr;
    QPoint m_pressPos;
    bool m_dropActive = false;
    // QPointer: vlákno po dohrání videa samo smaže (deleteLater) — ukazatel se vynuluje.
    QPointer<VideoHoverPreview> m_preview;
};

// Přerušovaná plocha (Pozadí / Spoty), která přijímá soubory z poolu na volné místo.
class DropZone : public QFrame {
    Q_OBJECT
public:
    explicit DropZone(QWidget *parent) : QFrame(parent) {
        setAcceptDrops(true);
        applyStyle(false);
    }

signals:
    void poolDropped(const QStringList &paths);

protected:
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (e->mimeData()->hasFormat(MediaPoolWidget::kMediaMime)) {
            applyStyle(true);
            e->acceptProposedAction();
        }
    }
    void dragLeaveEvent(QDragLeaveEvent *) override { applyStyle(false); }
    void dropEvent(QDropEvent *e) override {
        applyStyle(false);
        if (!e->mimeData()->hasFormat(MediaPoolWidget::kMediaMime)) return;
        e->acceptProposedAction();
        emit poolDropped(QString::fromUtf8(e->mimeData()->data(MediaPoolWidget::kMediaMime))
                             .split('\n', Qt::SkipEmptyParts));
    }

private:
    void applyStyle(bool active) {
        setStyleSheet(active
            ? "DropZone { border: 2px dashed #2f6fb3; border-radius: 8px; background: #e8f0fa; }"
            : "DropZone { border: 1.5px dashed #c4c7cd; border-radius: 8px; background: transparent; }");
    }
};

// Rámeček bloku: přijímá blok přetažený za úchyt (přeřazení) a ukazuje, kam se vloží
// (modrá čára nad nebo pod blokem).
class BlockFrame : public QFrame {
    Q_OBJECT
public:
    BlockFrame(const QString &key, int index, QWidget *parent = nullptr)
        : QFrame(parent), m_key(key), m_index(index) { setAcceptDrops(true); }

signals:
    // Blok `fromIndex` se má vložit před (after = false) nebo za tento blok.
    void blockDropped(int fromIndex, bool after);

protected:
    void paintEvent(QPaintEvent *e) override {
        QFrame::paintEvent(e);
        if (m_indicator == 0) return;
        QPainter p(this);
        p.setPen(QPen(QColor("#2f78d6"), 4));
        const int y = m_indicator < 0 ? 1 : height() - 2;
        p.drawLine(0, y, width(), y);
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (accepts(e->mimeData())) e->acceptProposedAction();
    }
    void dragMoveEvent(QDragMoveEvent *e) override {
        if (!accepts(e->mimeData())) return;
        const int indicator = e->position().y() < height() / 2.0 ? -1 : 1;
        if (indicator != m_indicator) { m_indicator = indicator; update(); }
        e->acceptProposedAction();
    }
    void dragLeaveEvent(QDragLeaveEvent *) override { m_indicator = 0; update(); }
    void dropEvent(QDropEvent *e) override {
        if (!accepts(e->mimeData())) return;
        const bool after = e->position().y() >= height() / 2.0;
        const int from = payload(e->mimeData()).second;
        m_indicator = 0;
        update();
        e->acceptProposedAction();
        emit blockDropped(from, after);
    }

private:
    static QPair<QString, int> payload(const QMimeData *mime) {
        const QString text = QString::fromUtf8(mime->data(ScenarioWidget::kBlockMime));
        const int colon = text.lastIndexOf(':');
        return {text.left(colon), text.mid(colon + 1).toInt()};
    }
    bool accepts(const QMimeData *mime) const {
        return mime->hasFormat(ScenarioWidget::kBlockMime) && payload(mime).first == m_key;
    }

    QString m_key;
    int m_index;
    int m_indicator = 0;  // -1 = čára nad blokem, 1 = pod blokem, 0 = žádná
};

// Úchyt v záhlaví bloku: chycením a přetažením se blok přesune na jinou pozici.
class BlockHandle : public QLabel {
public:
    BlockHandle(const QString &key, int index, QWidget *block, QWidget *parent)
        : QLabel("⠿", parent), m_key(key), m_index(index), m_block(block)
    {
        setCursor(Qt::OpenHandCursor);
        setToolTip("Chyťte a přetáhněte blok na jinou pozici");
        setStyleSheet("color: #6b7280; font-size: 18px; background: transparent; border: none; padding: 0 6px;");
    }

protected:
    void mousePressEvent(QMouseEvent *e) override { m_press = e->position().toPoint(); }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!(e->buttons() & Qt::LeftButton)) return;
        if ((e->position().toPoint() - m_press).manhattanLength() < 8) return;
        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        mime->setData(ScenarioWidget::kBlockMime, QString("%1:%2").arg(m_key).arg(m_index).toUtf8());
        drag->setMimeData(mime);
        QPixmap preview = m_block->grab().scaledToWidth(std::min(360, m_block->width()), Qt::SmoothTransformation);
        drag->setPixmap(preview);
        drag->setHotSpot(QPoint(12, 12));
        drag->exec(Qt::MoveAction);
    }

private:
    QString m_key;
    int m_index;
    QWidget *m_block;
    QPoint m_press;
};

// Dvě časové osy se společným měřítkem: nahoře Pozadí, pod ní Spoty, dole pravítko.
class TimelineWidget : public QWidget {
public:
    TimelineWidget(qint64 backgroundMs, std::vector<qint64> spotMs, QWidget *parent)
        : QWidget(parent), m_backgroundMs(backgroundMs), m_spotMs(std::move(spotMs))
    {
        setFixedHeight(66);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        constexpr int kLabelW = 56;
        const int barX = kLabelW;
        const int barW = width() - kLabelW - 4;
        const QFont base = p.font();
        QFont small = base;
        small.setPointSize(std::max(8, base.pointSize() - 1));
        p.setFont(small);

        auto drawBar = [&](int y, const QString &label) {
            p.setPen(QColor("#6b7280"));
            p.drawText(QRect(0, y, kLabelW - 6, 18), Qt::AlignRight | Qt::AlignVCenter, label);
            p.setPen(QColor("#d7d9dd"));
            p.setBrush(QColor("#f1f2f4"));
            p.drawRoundedRect(QRect(barX, y, barW, 18), 3, 3);
        };
        drawBar(0, "Pozadí");
        drawBar(22, "Spoty");

        if (m_backgroundMs <= 0) {
            p.setPen(QColor("#9a9da3"));
            p.drawText(QRect(barX, 0, barW, 18), Qt::AlignCenter, "bez pozadí");
            return;
        }
        qint64 spotsTotal = 0;
        for (qint64 ms : m_spotMs) spotsTotal += ms;
        // Měřítko podle delšího z obou — přesah Spotů přes Pozadí zůstane vidět.
        const qint64 shownMs = std::max(m_backgroundMs, spotsTotal);
        const double scale = static_cast<double>(barW) / shownMs;

        p.setPen(Qt::NoPen);
        p.setBrush(kBackgroundColor);
        p.drawRoundedRect(QRect(barX, 0, static_cast<int>(m_backgroundMs * scale), 18), 3, 3);
        p.setPen(Qt::white);
        p.drawText(QRect(barX, 0, static_cast<int>(m_backgroundMs * scale), 18), Qt::AlignCenter,
                   QString("Pozadí — %1 s").arg(formatSeconds(m_backgroundMs)));

        qint64 offset = 0;
        for (size_t i = 0; i < m_spotMs.size(); ++i) {
            const int x = barX + static_cast<int>(offset * scale);
            const int w = std::max(1, static_cast<int>(m_spotMs[i] * scale));
            const QRect r(x, 22, w, 18);
            p.setPen(Qt::NoPen);
            p.setBrush(kSpotColors[i % std::size(kSpotColors)]);
            p.drawRect(r);
            p.setPen(Qt::white);
            p.drawText(r, Qt::AlignCenter,
                       p.fontMetrics().elidedText(QString("Spot %1 — %2 s").arg(i + 1).arg(formatSeconds(m_spotMs[i])),
                                                  Qt::ElideRight, w - 4));
            offset += m_spotMs[i];
        }
        if (spotsTotal > m_backgroundMs) {
            // Přesah Spotů přes konec Pozadí: červený okraj a svislá čára na konci Pozadí.
            const int endX = barX + static_cast<int>(m_backgroundMs * scale);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(192, 57, 43, 110));
            p.drawRect(QRect(endX, 22, barX + barW - endX, 18));
            p.setPen(QPen(QColor("#c0392b"), 2));
            p.drawLine(endX, 0, endX, 42);
        }
        if (offset < m_backgroundMs) {
            // Nevyužitý zbytek šrafovaně.
            p.setPen(Qt::NoPen);
            p.setBrush(QBrush(QColor("#b9bcc3"), Qt::BDiagPattern));
            p.drawRect(QRect(barX + static_cast<int>(offset * scale), 22,
                             static_cast<int>((m_backgroundMs - offset) * scale), 18));
        }

        // Pravítko po rozumných krocích.
        qint64 stepMs = 1000;
        for (qint64 candidate : {1000, 2000, 5000, 10000, 15000, 30000, 60000}) {
            stepMs = candidate;
            if (shownMs / candidate <= 8) break;
        }
        p.setPen(QColor("#6b7280"));
        for (qint64 t = 0; t <= shownMs; t += stepMs) {
            const int x = barX + static_cast<int>(t * scale);
            p.drawLine(x, 42, x, 46);
            const QString text = QString("%1 s").arg(t / 1000);
            p.drawText(QRect(x - 20, 47, 40, 16), Qt::AlignCenter, text);
        }
    }

private:
    qint64 m_backgroundMs;
    std::vector<qint64> m_spotMs;
};
}

#include "ScenarioWidget.moc"

ScenarioWidget::ScenarioWidget(const QString &title, MediaPoolStore *pool, const QString &settingsKey,
                               QWidget *parent)
    : QFrame(parent), m_pool(pool), m_settingsKey(settingsKey)
{
    m_thumbPool.setMaxThreadCount(1);  // načítání miniatur nesmí zahltit procesor
    setFrameShape(QFrame::StyledPanel);
    setStyleSheet("ScenarioWidget { border: 1px solid #d7d9dd; border-radius: 8px; background: #fafafb; }");

    using namespace ToolbarStyle;

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);

    auto header = new QHBoxLayout();
    auto titleLabel = new QLabel(title, this);
    titleLabel->setStyleSheet("font-size: 12px; font-weight: 600; background: transparent;");
    header->addWidget(titleLabel);
    header->addStretch();
    auto resetBtn = new QPushButton("↺ Začít od začátku", this);
    resetBtn->setStyleSheet(compactBtnStyle);
    header->addWidget(resetBtn);
    layout->addLayout(header);
    connect(resetBtn, &QPushButton::clicked, this, [this] {
        const auto answer = QMessageBox::question(this, "Scénář",
            "Smazat celý scénář a začít od začátku? Soubory na disku ani pool se nezmění.");
        if (answer == QMessageBox::Yes) resetAll();
    });

    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_blocksContainer = new QWidget;
    m_blocksLayout = new QVBoxLayout(m_blocksContainer);
    m_blocksLayout->setContentsMargins(0, 0, 4, 0);
    scroll->setWidget(m_blocksContainer);
    layout->addWidget(scroll, 1);

    load();
    if (m_blocks.empty()) m_blocks.emplace_back();  // první blok je vždy
    rebuildUi();
}

void ScenarioWidget::showEvent(QShowEvent *event) {
    QFrame::showEvent(event);
    // Miniatury se načítají až při prvním zobrazení (otevření karty nečeká).
    if (!m_thumbsRequested) {
        m_thumbsRequested = true;
        loadThumbnailsAsync();
    }
}

void ScenarioWidget::loadThumbnailsAsync() {
    QStringList paths;
    auto add = [&](const Item &item) {
        if (!paths.contains(item.path)) paths << item.path;
    };
    for (const Block &b : m_blocks) {
        if (b.hasBackground) add(b.background);
        for (const Item &s : b.spots) add(s);
    }
    for (const QString &path : paths) {
        if (m_thumbnails.contains(path)) continue;
        auto *watcher = new QFutureWatcher<QImage>(this);
        connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, path] {
            const QImage image = watcher->result();
            watcher->deleteLater();
            if (!image.isNull()) {
                m_thumbnails.insert(path, image);
                rebuildUi();
            }
        });
        watcher->setFuture(QtConcurrent::run(&m_thumbPool, [path, stopping = &m_stopping]() {
            if (stopping->load()) return QImage();
            QString error;
            const MediaInfo info = probeMedia(path, error);
            return error.isEmpty() ? info.thumbnail : QImage();
        }));
    }
}

QImage ScenarioWidget::thumbnailFor(const QString &path) {
    const auto it = m_thumbnails.constFind(path);
    if (it != m_thumbnails.constEnd()) return it.value();
    // Miniatura z poolu, pokud tam soubor je (rychlejší než načítání).
    if (const MediaPoolEntry *entry = m_pool->find(path); entry && !entry->thumbnail.isNull()) {
        return entry->thumbnail;
    }
    return {};
}

qint64 ScenarioWidget::usedMs(const Block &block) const {
    qint64 total = 0;
    for (const Item &s : block.spots) total += s.durationMs;
    return total;
}

// Písmeno podle souboru pozadí v pořadí prvního výskytu: A, B, A, C…
QString ScenarioWidget::backgroundLetter(int block) const {
    const Block &target = m_blocks[static_cast<size_t>(block)];
    if (!target.hasBackground) return {};
    QStringList seen;
    for (int i = 0; i <= block; ++i) {
        const Block &b = m_blocks[static_cast<size_t>(i)];
        if (b.hasBackground && !seen.contains(b.background.path)) seen << b.background.path;
    }
    int n = static_cast<int>(seen.indexOf(target.background.path));
    QString letter;
    do {
        letter.prepend(QChar('A' + n % 26));
        n = n / 26 - 1;
    } while (n >= 0);
    return letter;
}

void ScenarioWidget::rebuildUi() {
    while (QLayoutItem *item = m_blocksLayout->takeAt(0)) {
        if (QWidget *w = item->widget()) w->deleteLater();
        delete item;
    }
    for (int i = 0; i < static_cast<int>(m_blocks.size()); ++i) {
        m_blocksLayout->addWidget(createBlockWidget(i));

        // Pod každým blokem "+" (přidat blok pod něj), od druhého bloku i "−" (odebrat blok nad tlačítkem).
        auto *buttons = new QWidget;
        auto *row = new QHBoxLayout(buttons);
        row->setContentsMargins(0, 0, 0, 0);
        auto *plus = new QPushButton("+", buttons);
        plus->setFixedSize(34, 26);
        plus->setToolTip("Přidat blok");
        row->addWidget(plus);
        connect(plus, &QPushButton::clicked, this, [this, i] { addBlockAfter(i); });
        auto *copy = new QPushButton("⧉", buttons);
        copy->setFixedSize(34, 26);
        copy->setToolTip("Kopírovat blok (kopie se vloží pod něj)");
        row->addWidget(copy);
        connect(copy, &QPushButton::clicked, this, [this, i] { copyBlock(i); });
        if (i > 0) {
            auto *minus = new QPushButton("−", buttons);
            minus->setFixedSize(34, 26);
            minus->setToolTip("Odebrat blok nad tlačítkem");
            row->addWidget(minus);
            connect(minus, &QPushButton::clicked, this, [this, i] { removeBlock(i); });
        }
        row->addStretch();
        m_blocksLayout->addWidget(buttons);
    }
    m_blocksLayout->addStretch();
}

QWidget *ScenarioWidget::createBlockWidget(int blockIndex) {
    const Block &block = m_blocks[static_cast<size_t>(blockIndex)];

    auto *frame = new BlockFrame(m_settingsKey, blockIndex);
    frame->setStyleSheet("QFrame#block { border: 0.5px solid #d7d9dd; border-radius: 10px; background: #ffffff; }");
    frame->setObjectName("block");
    // Výška bloku odpovídá obsahu — blok se nemá roztahovat do volného místa.
    frame->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(10, 8, 10, 8);

    const QString letter = backgroundLetter(blockIndex);
    const QString letterPart = letter.isEmpty() ? QString() : QString(" — Pozadí %1").arg(letter);
    auto *title = new QLabel(QString("Blok %1%2").arg(QString::number(blockIndex + 1), letterPart), frame);
    title->setStyleSheet("font-size: 12px; font-weight: 600; background: transparent; border: none;");
    auto *header = new QHBoxLayout();
    header->addWidget(new BlockHandle(m_settingsKey, blockIndex, frame, frame));
    header->addWidget(title);
    header->addStretch();
    layout->addLayout(header);
    connect(frame, &BlockFrame::blockDropped, this, [this, blockIndex](int from, bool after) {
        moveBlock(from, blockIndex + (after ? 1 : 0));
    });

    auto *zones = new QHBoxLayout();

    // --- Pozadí
    auto *bgZone = new DropZone(frame);
    auto *bgLayout = new QVBoxLayout(bgZone);
    auto *bgLabel = new QLabel("Pozadí", bgZone);
    bgLabel->setStyleSheet("color: #9a9da3; font-size: 11px; background: transparent; border: none;");
    bgLayout->addWidget(bgLabel);
    if (block.hasBackground) {
        auto *thumb = new ElementThumb(block.background.path, block.background.durationMs,
            block.background.isVideo, thumbnailFor(block.background.path), false, blockIndex, 0,
            false, false, block.background.durationMs > kTrimDurationMs + kTrimTolerance, bgZone);
        bgLayout->addWidget(thumb);
        connect(thumb, &ElementThumb::poolDropped, this, [this, blockIndex](const QStringList &paths) {
            if (!paths.isEmpty() && setBackground(blockIndex, paths.first())) { save(); rebuildUi(); }
        });
        connect(thumb, &ElementThumb::poolAppended, this, [this, blockIndex](const QStringList &paths) {
            if (!paths.isEmpty() && setBackground(blockIndex, paths.first())) { save(); rebuildUi(); }
        });
        connect(thumb, &ElementThumb::removeRequested, this, [this, blockIndex] { removeBackground(blockIndex); });
        connect(thumb, &ElementThumb::trimRequested, this, [this, blockIndex] { trimToTenSeconds(blockIndex, -1); });
    } else {
        auto *hint = new QLabel("přetáhněte sem\nz poolu", bgZone);
        hint->setAlignment(Qt::AlignCenter);
        hint->setStyleSheet("color: #9a9da3; font-size: 11px; background: transparent; border: none;");
        hint->setFixedSize(kThumbW, kThumbH);
        bgLayout->addWidget(hint);
    }
    connect(bgZone, &DropZone::poolDropped, this, [this, blockIndex](const QStringList &paths) {
        if (!paths.isEmpty() && setBackground(blockIndex, paths.first())) { save(); rebuildUi(); }
    });
    zones->addWidget(bgZone, 0, Qt::AlignTop);

    // --- Spoty
    auto *spotZone = new DropZone(frame);
    auto *spotOuter = new QVBoxLayout(spotZone);
    auto *spotLabel = new QLabel(block.hasBackground
        ? "Spoty (přehrají se postupně, přetažením změníte pořadí)"
        : "Spoty (nejdřív přetáhněte Pozadí)", spotZone);
    // Dlouhý popisek nesmí určovat minimální šířku bloku (scénář by se pak
    // musel posouvat do strany) — zalamuje se.
    spotLabel->setWordWrap(true);
    spotLabel->setStyleSheet("color: #9a9da3; font-size: 11px; background: transparent; border: none;");
    spotOuter->addWidget(spotLabel);
    auto *grid = new QGridLayout();
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(6);
    for (size_t j = 0; j < block.spots.size(); ++j) {
        const Item &spot = block.spots[j];
        auto *thumb = new ElementThumb(spot.path, spot.durationMs, spot.isVideo, thumbnailFor(spot.path),
                                       true, blockIndex, static_cast<int>(j),
                                       isLandscapeSpot(spot.width, spot.height), true,
                                       spot.durationMs > kTrimDurationMs + kTrimTolerance, spotZone);
        const int index = static_cast<int>(j);
        connect(thumb, &ElementThumb::trimRequested, this, [this, blockIndex, index] {
            trimToTenSeconds(blockIndex, index);
        });
        connect(thumb, &ElementThumb::poolDropped, this, [this, blockIndex, index](const QStringList &paths) {
            if (!paths.isEmpty() && replaceSpot(blockIndex, index, paths.first())) { save(); rebuildUi(); }
        });
        connect(thumb, &ElementThumb::poolAppended, this, [this, blockIndex](const QStringList &paths) {
            bool changed = false;
            for (const QString &path : paths) changed |= addSpot(blockIndex, path);
            if (changed) { save(); rebuildUi(); }
        });
        connect(thumb, &ElementThumb::spotDropped, this, [this, blockIndex, index](int fromBlock, int fromIndex) {
            if (fromBlock == blockIndex) { moveSpot(blockIndex, fromIndex, index); save(); rebuildUi(); }
        });
        connect(thumb, &ElementThumb::removeRequested, this, [this, blockIndex, index] {
            removeSpot(blockIndex, index);
        });
        grid->addWidget(thumb, static_cast<int>(j) / kSpotColumns, static_cast<int>(j) % kSpotColumns);
    }
    spotOuter->addLayout(grid);
    connect(spotZone, &DropZone::poolDropped, this, [this, blockIndex](const QStringList &paths) {
        bool changed = false;
        for (const QString &path : paths) changed |= addSpot(blockIndex, path);
        if (changed) { save(); rebuildUi(); }
    });
    zones->addWidget(spotZone, 1);
    if (!m_spotsEnabled) {
        spotLabel->setText("Do této části se Spoty nevkládají — jen Pozadí.");
        spotZone->setAcceptDrops(false);
        spotZone->setEnabled(false);
    }
    layout->addLayout(zones);

    // --- Časové osy a součty
    std::vector<qint64> spotMs;
    for (const Item &s : block.spots) spotMs.push_back(s.durationMs);
    layout->addWidget(new TimelineWidget(block.hasBackground ? block.background.durationMs : 0, spotMs, frame));
    const qint64 bgMs = block.hasBackground ? block.background.durationMs : 0;
    auto *summary = new QLabel(QString("Pozadí: <b>%1 s</b> &nbsp;·&nbsp; Spoty: <b>%2 s</b> &nbsp;·&nbsp; Zbývá: %3 s")
        .arg(formatSeconds(bgMs), formatSeconds(usedMs(block)), formatSeconds(bgMs - usedMs(block))), frame);
    summary->setStyleSheet("color: #6b7280; font-size: 11px; background: transparent; border: none;");
    layout->addWidget(summary);

    // Součet Spotů přes délku Pozadí: červená blikající chyba (Spot se přidat dal, ale
    // výsledek by byl neplatný).
    if (block.hasBackground && usedMs(block) > bgMs) {
        auto *error = new QLabel("Chyba, celkový čas spotů je delší než čas pozadí!", frame);
        auto *timer = new QTimer(error);
        timer->setInterval(500);
        bool on = true;
        auto apply = [error](bool visible) {
            error->setStyleSheet(QString("color: %1; font-size: 12px; font-weight: 700; "
                                         "background: transparent; border: none;")
                                     .arg(visible ? "#c0392b" : "transparent"));
        };
        apply(true);
        QObject::connect(timer, &QTimer::timeout, error, [apply, on]() mutable { on = !on; apply(on); });
        timer->start();
        layout->addWidget(error);
    }
    return frame;
}

bool ScenarioWidget::entryFromPool(const QString &path, Item &item) {
    const MediaPoolEntry *entry = m_pool->find(path);
    if (!entry || entry->loading || entry->missing) {
        QMessageBox::information(this, "Scénář",
            QString("Soubor „%1“ se ještě kontroluje nebo není dostupný, nelze ho použít.")
                .arg(QFileInfo(path).fileName()));
        return false;
    }
    item = {entry->path, entry->durationMs, entry->durationMs, entry->width, entry->height, entry->isVideo};
    m_thumbnails.insert(entry->path, entry->thumbnail);
    return true;
}

bool ScenarioWidget::checkSpotResolution(const Item &item) {
    if (isLandscapeSpot(item.width, item.height) || isPortraitSpot(item.width, item.height)) {
        return true;
    }
    QMessageBox::information(this, "Scénář",
        QString("Spot musí mít rozlišení 1920×1080 px nebo 1080×1920 px (tolerance ±2 px), "
                "soubor „%1“ má %2×%3 px.")
            .arg(QFileInfo(item.path).fileName()).arg(item.width).arg(item.height));
    return false;
}

void ScenarioWidget::trimToTenSeconds(int block, int spotIndex) {
    Block &b = m_blocks[static_cast<size_t>(block)];
    if (spotIndex < 0) {
        b.background.durationMs = kTrimDurationMs;
    } else if (spotIndex < static_cast<int>(b.spots.size())) {
        b.spots[static_cast<size_t>(spotIndex)].durationMs = kTrimDurationMs;
    }
    save();
    rebuildUi();
}

bool ScenarioWidget::setBackground(int block, const QString &path) {
    Item item;
    if (!entryFromPool(path, item)) return false;
    if (item.width != kBackgroundWidth || item.height != kBackgroundHeight) {
        QMessageBox::information(this, "Scénář",
            QString("Pozadí musí mít rozlišení %1×%2 px, soubor „%3“ má %4×%5 px.")
                .arg(kBackgroundWidth).arg(kBackgroundHeight)
                .arg(QFileInfo(path).fileName()).arg(item.width).arg(item.height));
        return false;
    }
    Block &b = m_blocks[static_cast<size_t>(block)];
    b.hasBackground = true;
    b.background = item;
    return true;
}

bool ScenarioWidget::addSpot(int block, const QString &path) {
    Block &b = m_blocks[static_cast<size_t>(block)];
    if (!b.hasBackground) {
        QMessageBox::information(this, "Scénář", "Nejdřív přetáhněte do bloku Pozadí.");
        return false;
    }
    Item item;
    if (!entryFromPool(path, item) || !checkSpotResolution(item)) return false;
    // Přesah délky pozadí se nezakazuje — blok ho zobrazí jako chybu.
    b.spots.push_back(item);
    return true;
}

bool ScenarioWidget::replaceSpot(int block, int index, const QString &path) {
    Block &b = m_blocks[static_cast<size_t>(block)];
    Item item;
    if (!entryFromPool(path, item) || !checkSpotResolution(item)) return false;
    b.spots[static_cast<size_t>(index)] = item;
    return true;
}

void ScenarioWidget::moveSpot(int block, int from, int to) {
    auto &spots = m_blocks[static_cast<size_t>(block)].spots;
    if (from == to || from < 0 || to < 0 || from >= static_cast<int>(spots.size()) ||
        to >= static_cast<int>(spots.size())) return;
    Item moved = spots[static_cast<size_t>(from)];
    spots.erase(spots.begin() + from);
    spots.insert(spots.begin() + to, moved);
}

void ScenarioWidget::removeSpot(int block, int index) {
    auto &spots = m_blocks[static_cast<size_t>(block)].spots;
    if (index < 0 || index >= static_cast<int>(spots.size())) return;
    spots.erase(spots.begin() + index);
    save();
    rebuildUi();
}

void ScenarioWidget::removeBackground(int block) {
    Block &b = m_blocks[static_cast<size_t>(block)];
    if (!b.spots.empty()) {
        QMessageBox::information(this, "Scénář", "Nejdřív odeberte Spoty z tohoto bloku.");
        return;
    }
    b.hasBackground = false;
    save();
    rebuildUi();
}

void ScenarioWidget::addBlockAfter(int block) {
    m_blocks.insert(m_blocks.begin() + block + 1, Block());
    save();
    rebuildUi();
}

void ScenarioWidget::copyBlock(int block) {
    if (block < 0 || block >= static_cast<int>(m_blocks.size())) return;
    const Block copy = m_blocks[static_cast<size_t>(block)];
    m_blocks.insert(m_blocks.begin() + block + 1, copy);
    save();
    rebuildUi();
}

// `insertBefore` = pozice (před stávajícím pořadím), na kterou se blok `from` vloží.
void ScenarioWidget::moveBlock(int from, int insertBefore) {
    const int count = static_cast<int>(m_blocks.size());
    if (from < 0 || from >= count || insertBefore < 0 || insertBefore > count) return;
    if (insertBefore == from || insertBefore == from + 1) return;  // beze změny
    Block moved = std::move(m_blocks[static_cast<size_t>(from)]);
    m_blocks.erase(m_blocks.begin() + from);
    const int target = insertBefore > from ? insertBefore - 1 : insertBefore;
    m_blocks.insert(m_blocks.begin() + target, std::move(moved));
    save();
    rebuildUi();
}

void ScenarioWidget::removeBlock(int block) {
    if (block <= 0 || block >= static_cast<int>(m_blocks.size())) return;
    const Block &b = m_blocks[static_cast<size_t>(block)];
    if (b.hasBackground || !b.spots.empty()) {
        const auto answer = QMessageBox::question(this, "Scénář",
            QString("Odebrat blok %1 včetně jeho Pozadí a Spotů?").arg(block + 1));
        if (answer != QMessageBox::Yes) return;
    }
    m_blocks.erase(m_blocks.begin() + block);
    save();
    rebuildUi();
}

void ScenarioWidget::resetAll() {
    m_blocks.clear();
    m_blocks.emplace_back();
    save();
    rebuildUi();
}

QJsonArray ScenarioWidget::toJson() const {
    auto itemJson = [](const Item &i) {
        return QJsonObject{{"path", i.path}, {"durationMs", i.durationMs},
                           {"sourceDurationMs", i.sourceDurationMs}, {"width", i.width},
                           {"height", i.height}, {"isVideo", i.isVideo}};
    };
    QJsonArray blocks;
    for (const Block &b : m_blocks) {
        QJsonObject block;
        if (b.hasBackground) block["background"] = itemJson(b.background);
        QJsonArray spots;
        for (const Item &s : b.spots) spots.append(itemJson(s));
        block["spots"] = spots;
        blocks.append(block);
    }
    return blocks;
}

namespace {
// Rozumné meze pro položky načtené ze souboru — nesmyslné hodnoty (poškozený
// nebo ručně upravený soubor) by zamrazily pravítko časové osy a enkodér.
constexpr qint64 kMaxItemDurationMs = 24LL * 3600 * 1000;
constexpr int kMaxItemSide = 16384;

// Cesta s URL schématem by FFmpeg otevřel jako síťový zdroj (načtení sdíleného
// scénáře by spustilo HTTP požadavky). UNC cesty a písmena disků (C:\) nejsou URL.
bool isUrlLikePath(const QString &path) {
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+://"));
    if (scheme.match(path).hasMatch()) return true;
    for (const char *prefix : {"file:", "http:", "https:", "ftp:"}) {
        if (path.startsWith(QLatin1String(prefix), Qt::CaseInsensitive)) return true;
    }
    return false;
}

QString validateItemJson(const QJsonValue &value) {
    if (!value.isObject()) return "položka scénáře není objekt";
    const QJsonObject o = value.toObject();
    const QString path = o["path"].toString();
    if (path.isEmpty()) return "položka scénáře nemá cestu k souboru";
    if (isUrlLikePath(path)) return "položka scénáře odkazuje na URL nebo síťový zdroj, jen místní cesty a UNC sdílení jsou povoleny";
    for (const char *key : {"durationMs", "sourceDurationMs"}) {
        if (!o.contains(key)) continue;
        const double d = o[key].toDouble(-1);
        if (!(d > 0 && d <= static_cast<double>(kMaxItemDurationMs))) return "položka scénáře má neplatnou délku";
    }
    if (!o.contains("durationMs")) return "položka scénáře nemá délku";
    for (const char *key : {"width", "height"}) {
        const int v = o[key].toInt(-1);
        if (v < 0 || v > kMaxItemSide) return "položka scénáře má neplatné rozlišení";
    }
    return {};
}
}

QString ScenarioWidget::validateJson(const QJsonArray &blocks) {
    for (const QJsonValue &value : blocks) {
        if (!value.isObject()) return "blok scénáře není objekt";
        const QJsonObject o = value.toObject();
        if (o.contains("background")) {
            const QString error = validateItemJson(o["background"]);
            if (!error.isEmpty()) return error;
        }
        if (o.contains("spots") && !o["spots"].isArray()) return "seznam Spotů není pole";
        for (const QJsonValue &spot : o["spots"].toArray()) {
            const QString error = validateItemJson(spot);
            if (!error.isEmpty()) return error;
        }
    }
    return {};
}

void ScenarioWidget::fromJson(const QJsonArray &blocks) {
    auto itemFrom = [](const QJsonObject &o) {
        Item item;
        item.path = o["path"].toString();
        item.durationMs = static_cast<qint64>(o["durationMs"].toDouble());
        item.sourceDurationMs = static_cast<qint64>(o["sourceDurationMs"].toDouble(item.durationMs));
        item.width = o["width"].toInt();
        item.height = o["height"].toInt();
        item.isVideo = o["isVideo"].toBool();
        return item;
    };
    m_blocks.clear();
    for (const QJsonValue &value : blocks) {
        const QJsonObject o = value.toObject();
        Block block;
        if (o.contains("background")) {
            block.hasBackground = true;
            block.background = itemFrom(o["background"].toObject());
        }
        // Do části bez Spotů (Center) se Spoty nikdy nevkládají.
        if (m_spotsEnabled) {
            for (const QJsonValue &spot : o["spots"].toArray()) block.spots.push_back(itemFrom(spot.toObject()));
        }
        m_blocks.push_back(std::move(block));
    }
    if (m_blocks.empty()) m_blocks.emplace_back();
    save();
    rebuildUi();
    loadThumbnailsAsync();  // miniatury načtených souborů (jinak by zůstaly prázdné)
}

void ScenarioWidget::load() {
    QSettings settings;
    const int count = settings.beginReadArray(m_settingsKey);
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        const QString type = settings.value("type").toString();
        if (type == "block") {
            m_blocks.emplace_back();
            continue;
        }
        if (m_blocks.empty()) continue;
        Item item;
        item.path = settings.value("path").toString();
        item.durationMs = settings.value("durationMs").toLongLong();
        item.sourceDurationMs = settings.value("sourceDurationMs", item.durationMs).toLongLong();
        item.width = settings.value("width").toInt();
        item.height = settings.value("height").toInt();
        item.isVideo = settings.value("isVideo").toBool();
        if (type == "bg") {
            m_blocks.back().hasBackground = true;
            m_blocks.back().background = std::move(item);
        } else if (type == "spot") {
            m_blocks.back().spots.push_back(std::move(item));
        }
    }
    settings.endArray();
}

void ScenarioWidget::save() {
    QSettings settings;
    int count = 0;
    for (const Block &b : m_blocks) count += 1 + (b.hasBackground ? 1 : 0) + static_cast<int>(b.spots.size());

    settings.beginWriteArray(m_settingsKey, count);
    int index = 0;
    auto writeItem = [&](const char *type, const Item &item) {
        settings.setArrayIndex(index++);
        settings.setValue("type", type);
        settings.setValue("path", item.path);
        settings.setValue("durationMs", item.durationMs);
        settings.setValue("sourceDurationMs", item.sourceDurationMs);
        settings.setValue("width", item.width);
        settings.setValue("height", item.height);
        settings.setValue("isVideo", item.isVideo);
    };
    for (const Block &b : m_blocks) {
        settings.setArrayIndex(index++);
        settings.setValue("type", "block");
        if (b.hasBackground) writeItem("bg", b.background);
        for (const Item &s : b.spots) writeItem("spot", s);
    }
    settings.endArray();
    emit changed();
}

std::vector<ScenarioBlockInfo> ScenarioWidget::snapshot() const {
    auto convert = [](const Item &item) {
        return ScenarioItemInfo{item.path, item.durationMs, item.width, item.height, item.isVideo};
    };
    std::vector<ScenarioBlockInfo> result;
    for (const Block &b : m_blocks) {
        ScenarioBlockInfo info;
        info.hasBackground = b.hasBackground;
        if (b.hasBackground) info.background = convert(b.background);
        for (const Item &spot : b.spots) info.spots.push_back(convert(spot));
        result.push_back(std::move(info));
    }
    return result;
}

void ScenarioWidget::setSpotsEnabled(bool enabled) {
    m_spotsEnabled = enabled;
    if (!enabled) {
        // Dříve uložené Spoty v části bez Spotů (Center) by nešly odebrat a Kontrola
        // by je počítala, přitom je enkodér ignoruje.
        for (Block &b : m_blocks) b.spots.clear();
        save();
    }
    rebuildUi();
}
