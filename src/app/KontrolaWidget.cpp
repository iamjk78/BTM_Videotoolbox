#include "KontrolaWidget.hpp"
#include <QMouseEvent>
#include <functional>
#include "MediaProbe.hpp"
#include "ScenarioWidget.hpp"
#include "ThumbnailCache.hpp"
#include "VideoHoverPreview.hpp"
#include <QButtonGroup>
#include <QEnterEvent>
#include <QFileInfo>
#include <QFrame>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>

namespace {
using Blocks = std::vector<ScenarioBlockInfo>;

constexpr const char *kPartNames[3] = {"Levá", "Pravá", "Center"};
constexpr const char *kSettingsViewKey = "ledShopfront/kontrolaView";

// Barvy shodné se scénářem: Pozadí podle písmene, Spoty střídavě.
const QColor kBackgroundColors[] = {QColor("#7a8aa6"), QColor("#8a6a2a"), QColor("#7a2a3d"),
                                    QColor("#5a4a9a"), QColor("#2a7a7a"), QColor("#6a7a2a")};
const QColor kSpotColors[] = {QColor("#3d7a4a"), QColor("#2d5a8c"), QColor("#8a6a2a"),
                              QColor("#7a2a3d"), QColor("#5a4a9a"), QColor("#2a7a7a")};

constexpr int kNamesRowHeight = 22;
constexpr int kThumbRowHeight = 80;

qint64 blockDuration(const ScenarioBlockInfo &b) { return b.hasBackground ? b.background.durationMs : 0; }

qint64 spotsTotal(const ScenarioBlockInfo &b) {
    qint64 total = 0;
    for (const auto &s : b.spots) total += s.durationMs;
    return total;
}

qint64 totalDuration(const Blocks &blocks) {
    qint64 total = 0;
    for (const auto &b : blocks) total += blockDuration(b);
    return total;
}

bool near(int actual, int expected) { return std::abs(actual - expected) <= 2; }
bool isLandscapeSpot(int w, int h) { return near(w, 1920) && near(h, 1080); }

// Index písmene Pozadí podle souboru v pořadí prvního výskytu (jako ve scénáři).
int letterIndex(const Blocks &blocks, int block) {
    QStringList seen;
    for (int i = 0; i <= block; ++i) {
        const auto &b = blocks[static_cast<size_t>(i)];
        if (b.hasBackground && !seen.contains(b.background.path)) seen << b.background.path;
    }
    return static_cast<int>(seen.indexOf(blocks[static_cast<size_t>(block)].background.path));
}

struct Segment {
    qint64 startMs = 0;
    qint64 durationMs = 0;
    int row = 0;  // 0 = Pozadí, 1 = Spoty
    QColor color;
    QString label;
    ScenarioItemInfo item;
    bool isBackground = false;
    bool overflow = false;  // Spot přesahuje konec svého Pozadí
};

std::vector<Segment> buildSegments(const Blocks &blocks) {
    std::vector<Segment> segments;
    qint64 pos = 0;
    for (size_t i = 0; i < blocks.size(); ++i) {
        const auto &b = blocks[i];
        if (!b.hasBackground) continue;
        const int letter = letterIndex(blocks, static_cast<int>(i));
        Segment bg;
        bg.startMs = pos;
        bg.durationMs = b.background.durationMs;
        bg.row = 0;
        bg.color = kBackgroundColors[letter % std::size(kBackgroundColors)];
        bg.label = QFileInfo(b.background.path).fileName();
        bg.item = b.background;
        bg.isBackground = true;
        segments.push_back(bg);

        qint64 spos = pos;
        for (size_t j = 0; j < b.spots.size(); ++j) {
            Segment sp;
            sp.startMs = spos;
            sp.durationMs = b.spots[j].durationMs;
            sp.row = 1;
            sp.color = kSpotColors[j % std::size(kSpotColors)];
            sp.label = QFileInfo(b.spots[j].path).fileName();
            sp.item = b.spots[j];
            sp.overflow = spos + sp.durationMs > pos + bg.durationMs;
            segments.push_back(sp);
            spos += sp.durationMs;
        }
        pos += bg.durationMs;
    }
    return segments;
}

// Miniatura segmentu na časové ose: statický náhled, po najetí myší se video přehraje.
class HoverThumb : public QWidget {
public:
    HoverThumb(const Segment &segment, std::function<void(const QString &)> onPicked, QWidget *parent)
        : QWidget(parent), m_onPicked(std::move(onPicked)), m_item(segment.item),
          m_rotate(!segment.isBackground && isLandscapeSpot(segment.item.width, segment.item.height)),
          m_overflow(segment.overflow)
    {
        connect(&ThumbnailCache::instance(), &ThumbnailCache::loaded, this, [this](const QString &path) {
            if (path == m_item.path) update();
        });
        ThumbnailCache::instance().get(m_item.path);  // spustí načtení, pokud chybí
    }
    ~HoverThumb() override { stopPreview(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        // Bez barevného podkladu; šířka segmentu = délka úseku na časové ose.
        QImage img = m_frame.isNull() ? ThumbnailCache::instance().get(m_item.path) : m_frame;
        if (!img.isNull()) {
            if (m_rotate) img = img.transformed(QTransform().rotate(90), Qt::SmoothTransformation);
            // Segment má poměr stran miniatury — vyplní se celý, bez ořezu a deformace.
            const QSize fit = img.size().scaled(size(), Qt::KeepAspectRatio);
            QRect target(QPoint(0, 0), fit);
            target.moveCenter(rect().center());
            p.drawImage(target, img);
        } else {
            p.fillRect(rect(), QColor("#f1f2f4"));
        }
        p.setPen(QPen(m_overflow ? QColor("#c0392b") : QColor(0, 0, 0, 60), m_overflow ? 2 : 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && m_onPicked) m_onPicked(m_item.path);
    }
    void enterEvent(QEnterEvent *) override { startPreview(); }
    void leaveEvent(QEvent *) override { stopPreview(); }

private:
    void startPreview() {
        if (!m_item.isVideo || m_preview || !QFileInfo::exists(m_item.path)) return;
        QSize frameSize(160, 90);
        if (m_item.width > 0 && m_item.height > 0) {
            frameSize = QSize(m_item.width, m_item.height).scaled(160, 160, Qt::KeepAspectRatio);
            frameSize = QSize(std::max(2, frameSize.width() & ~1), std::max(2, frameSize.height() & ~1));
        }
        m_preview = new VideoHoverPreview(m_item.path, frameSize);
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

    std::function<void(const QString &)> m_onPicked;
    ScenarioItemInfo m_item;
    bool m_rotate;
    bool m_overflow;
    QImage m_frame;
    QPointer<VideoHoverPreview> m_preview;
};

// Jedna dráha časové osy jedné části (Levá/Pravá/Center): Pozadí nahoře, Spoty pod ním.
class LaneTrack : public QWidget {
public:
    // Klik na segment (název v bloku nebo miniatura) — cesta jeho souboru.
    std::function<void(const QString &)> onPicked;

    LaneTrack(std::vector<Segment> segments, qint64 totalMs, qint64 axisMs, bool thumbs, QWidget *parent)
        : QWidget(parent), m_segments(std::move(segments)), m_totalMs(totalMs), m_axisMs(std::max<qint64>(axisMs, 1)),
          m_thumbs(thumbs), m_rowHeight(thumbs ? kThumbRowHeight : kNamesRowHeight)
    {
        setFixedHeight(m_rowHeight * 2 + 2);
        if (thumbs) {
            for (const Segment &seg : m_segments) {
                auto *thumb = new HoverThumb(seg, [this](const QString &path) { if (onPicked) onPicked(path); }, this);
                m_thumbWidgets.push_back(thumb);
            }
        }
    }

protected:
    void resizeEvent(QResizeEvent *e) override {
        QWidget::resizeEvent(e);
        updateThumbGeometry();
    }
    // Režim názvů: segmenty jsou kreslené, klik se hledá podle řádku a času
    // (miniatury mají vlastní widgety, které klik zpracují samy).
    void mousePressEvent(QMouseEvent *event) override {
        if (m_thumbs || event->button() != Qt::LeftButton || !onPicked) return;
        const int row = event->position().toPoint().y() / m_rowHeight;
        const qint64 timeMs = static_cast<qint64>(event->position().x() * m_axisMs / std::max(1, width()));
        for (const Segment &seg : m_segments) {
            if (seg.row == row && timeMs >= seg.startMs && timeMs < seg.startMs + seg.durationMs) {
                onPicked(seg.item.path);
                return;
            }
        }
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const double scale = static_cast<double>(width()) / m_axisMs;
        p.fillRect(rect(), QColor("#f1f2f4"));
        QFont small = p.font();
        small.setPointSize(std::max(8, small.pointSize() - 1));
        p.setFont(small);

        if (!m_thumbs) {
            for (const Segment &seg : m_segments) {
                const QRect r(static_cast<int>(seg.startMs * scale), seg.row * m_rowHeight + 1,
                              std::max(2, static_cast<int>(seg.durationMs * scale) - 1), m_rowHeight - 1);
                p.fillRect(r, seg.color);
                if (seg.overflow) p.fillRect(r, QColor(192, 57, 43, 120));
                p.setPen(Qt::white);
                p.drawText(r.adjusted(4, 0, -4, 0), Qt::AlignCenter,
                           p.fontMetrics().elidedText(seg.label, Qt::ElideRight, std::max(0, r.width() - 8)));
            }
        }
        if (m_totalMs < m_axisMs) {
            // Kratší než nejdelší: šrafovaný zbytek a červená čára na konci.
            const int endX = static_cast<int>(m_totalMs * scale);
            p.setPen(Qt::NoPen);
            p.setBrush(QBrush(QColor("#b9bcc3"), Qt::BDiagPattern));
            p.drawRect(QRect(endX, 0, width() - endX, height()));
            p.setPen(QPen(QColor("#c0392b"), 2));
            p.drawLine(endX, 0, endX, height());
        }
    }

private:
    // V režimu miniatur mají Pozadí i Spoty výšku podle poměru stran svého obrazu
    // (Pozadí 16:9, Spot na výšku 9:16) a šířku podle délky — nic se neořezává ani
    // nedeformuje. Řádek je tak vysoký jako nejvyšší miniatura v něm.
    static double aspectOf(const Segment &seg) {
        double w = seg.item.width, h = seg.item.height;
        if (w <= 0 || h <= 0) { w = 16; h = 9; }
        // Spot 1920×1080 se zobrazuje otočený na výšku.
        if (!seg.isBackground && isLandscapeSpot(seg.item.width, seg.item.height)) std::swap(w, h);
        return h / w;
    }

    void updateThumbGeometry() {
        if (!m_thumbs) return;
        const double scale = static_cast<double>(width()) / m_axisMs;
        int rowHeight[2] = {0, 0};
        for (const Segment &seg : m_segments) {
            const int w = std::max(2, static_cast<int>(seg.durationMs * scale) - 1);
            rowHeight[seg.row] = std::max(rowHeight[seg.row], static_cast<int>(w * aspectOf(seg)));
        }
        const int spotsY = rowHeight[0] + 2;
        for (size_t i = 0; i < m_thumbWidgets.size(); ++i) {
            const Segment &seg = m_segments[i];
            const int w = std::max(2, static_cast<int>(seg.durationMs * scale) - 1);
            const int h = std::max(2, static_cast<int>(w * aspectOf(seg)));
            m_thumbWidgets[i]->setGeometry(static_cast<int>(seg.startMs * scale),
                                           seg.row == 0 ? 1 : spotsY, w, h);
        }
        const int wanted = std::max(rowHeight[0], kThumbRowHeight) + 2 + rowHeight[1];
        if (height() != wanted) setFixedHeight(wanted);
    }

    std::vector<Segment> m_segments;
    qint64 m_totalMs;
    qint64 m_axisMs;
    bool m_thumbs;
    int m_rowHeight;
    std::vector<HoverThumb *> m_thumbWidgets;
};

// Pravítko pod dráhami.
class Ruler : public QWidget {
public:
    Ruler(qint64 axisMs, QWidget *parent) : QWidget(parent), m_axisMs(std::max<qint64>(axisMs, 1)) { setFixedHeight(18); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        QFont small = p.font();
        small.setPointSize(std::max(8, small.pointSize() - 1));
        p.setFont(small);
        qint64 stepMs = 1000;
        for (qint64 candidate : {1000, 2000, 5000, 10000, 15000, 30000, 60000, 120000}) {
            stepMs = candidate;
            if (m_axisMs / candidate <= 10) break;
        }
        p.setPen(QColor("#6b7280"));
        const double scale = static_cast<double>(width() - 1) / m_axisMs;
        for (qint64 t = 0; t <= m_axisMs; t += stepMs) {
            const int x = static_cast<int>(t * scale);
            p.drawLine(x, 0, x, 4);
            // Krajní popisky se nesmí oříznout: první zarovnaný vlevo, poslední vpravo.
            QRect textRect(x - 24, 4, 48, 14);
            Qt::Alignment align = Qt::AlignCenter;
            if (t == 0) { textRect = QRect(0, 4, 48, 14); align = Qt::AlignLeft | Qt::AlignVCenter; }
            else if (x + 24 > width()) { textRect = QRect(width() - 48, 4, 48, 14); align = Qt::AlignRight | Qt::AlignVCenter; }
            p.drawText(textRect, align, QString("%1 s").arg(t / 1000));
        }
    }

private:
    qint64 m_axisMs;
};

struct Check {
    int severity;  // 0 = chyba, 1 = varování, 2 = v pořádku
    QString text;
};

QString secondsText(qint64 ms) { return formatSeconds(ms) + " s"; }

// Všechny kontroly scénářů (shoda času mezi částmi, přesah Spotů, chybějící
// Pozadí, nedostupné soubory) — sdílené kartou Kontrola i tlačítkem vytvoření videa.
std::vector<Check> buildChecks(const Blocks (&parts)[3], const QStringList &missingPaths) {
    qint64 totals[3];
    size_t maxBlocks = 0;
    for (int i = 0; i < 3; ++i) {
        totals[i] = totalDuration(parts[i]);
        maxBlocks = std::max(maxBlocks, parts[i].size());
    }
    std::vector<Check> checks;

    // Celkový čas mezi třemi částmi.
    const qint64 longest = std::max({totals[0], totals[1], totals[2]});
    bool totalsEqual = true;
    for (int p = 0; p < 3; ++p) {
        if (totals[p] != longest) {
            totalsEqual = false;
            QStringList longestNames;
            for (int q = 0; q < 3; ++q) if (totals[q] == longest) longestNames << kPartNames[q];
            checks.push_back({0, QString("%1 je o %2 kratší než nejdelší část (%3) — playlisty se na obrazovkách rozejdou.")
                .arg(kPartNames[p], secondsText(longest - totals[p]), longestNames.join(", "))});
        }
    }
    if (totalsEqual) checks.push_back({2, QString("Celkový čas všech tří částí je shodný: %1.").arg(secondsText(longest))});

    // Shoda času v každém bloku.
    bool blocksEqual = true;
    for (size_t i = 0; i < maxBlocks; ++i) {
        qint64 d[3];
        bool differs = false;
        for (int p = 0; p < 3; ++p) {
            d[p] = i < parts[p].size() ? blockDuration(parts[p][i]) : -1;
            if (d[p] != d[0]) differs = true;
        }
        if (differs) {
            blocksEqual = false;
            QStringList cells;
            for (int p = 0; p < 3; ++p) cells << QString("%1 %2").arg(kPartNames[p], d[p] < 0 ? "chybí" : secondsText(d[p]));
            checks.push_back({0, QString("Blok %1: čas se liší (%2).").arg(i + 1).arg(cells.join(", "))});
        }
    }
    if (blocksEqual && maxBlocks > 0) {
        checks.push_back({2, QString("Časy všech %1 bloků se shodují.").arg(maxBlocks)});
    }

    // Kontroly uvnitř jednotlivých částí.
    bool partsOk = true;
    for (int p = 0; p < 3; ++p) {
        for (size_t i = 0; i < parts[p].size(); ++i) {
            const auto &b = parts[p][i];
            if (!b.hasBackground && !b.spots.empty()) {
                partsOk = false;
                checks.push_back({0, QString("%1, blok %2: má Spoty, ale chybí Pozadí.").arg(kPartNames[p]).arg(i + 1)});
            } else if (!b.hasBackground) {
                checks.push_back({1, QString("%1, blok %2: nemá Pozadí.").arg(kPartNames[p]).arg(i + 1)});
            } else if (spotsTotal(b) > b.background.durationMs) {
                partsOk = false;
                checks.push_back({0, QString("%1, blok %2: součet Spotů (%3) je delší než Pozadí (%4).")
                    .arg(kPartNames[p]).arg(i + 1).arg(secondsText(spotsTotal(b)), secondsText(b.background.durationMs))});
            }
        }
    }

    // Nedostupné soubory (výsledek asynchronní kontroly).
    for (const QString &missing : missingPaths) {
        for (int p = 0; p < 3; ++p) {
            for (size_t i = 0; i < parts[p].size(); ++i) {
                const auto &b = parts[p][i];
                bool uses = b.hasBackground && b.background.path == missing;
                for (const auto &s : b.spots) uses |= s.path == missing;
                if (uses) {
                    checks.push_back({1, QString("%1, blok %2: soubor %3 není dostupný (např. odpojený disk).")
                        .arg(kPartNames[p]).arg(i + 1).arg(QFileInfo(missing).fileName())});
                }
            }
        }
    }
    if (partsOk) checks.push_back({2, "Žádné Spoty nepřesahují své Pozadí a každý blok s obsahem má Pozadí."});

    return checks;
}
}

KontrolaWidget::KontrolaWidget(ScenarioWidget *left, ScenarioWidget *right, ScenarioWidget *center,
                               QWidget *parent)
    : QWidget(parent)
{
    m_scenarios[0] = left;
    m_scenarios[1] = right;
    m_scenarios[2] = center;
    m_view = static_cast<View>(std::clamp(QSettings().value(kSettingsViewKey, 0).toInt(), 0, 1));

    auto outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // Výška miniatur závisí na šířce. Při objevování a mizení svislého posuvníku
    // (okno o něco vyšší/nižší než obsah) by se šířka měnila sem a tam a obsah by
    // se donekonečna přepočítával — trvalý posuvník šířku ustálí.
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    outer->addWidget(scroll);

    auto content = new QWidget;
    auto layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 10, 12, 10);

    // Přepínač zobrazení — stejný vzhled jako podzáložky.
    auto bar = new QFrame(content);
    bar->setObjectName("viewBar");
    bar->setStyleSheet("QFrame#viewBar { background: #e3e5e8; border-radius: 7px; }");
    auto barLayout = new QHBoxLayout(bar);
    barLayout->setContentsMargins(2, 2, 2, 2);
    barLayout->setSpacing(2);
    auto group = new QButtonGroup(this);
    const char *titles[2] = {"Časová osa", "Časová osa s miniaturami"};
    for (int i = 0; i < 2; ++i) {
        auto *button = new QPushButton(titles[i], bar);
        button->setCheckable(true);
        button->setFixedHeight(24);
        button->setStyleSheet(
            "QPushButton { border: none; border-radius: 5px; padding: 3px 14px; background: transparent; color: #2b2f36; }"
            "QPushButton:hover:!checked { background: rgba(0, 0, 0, 0.06); }"
            "QPushButton:checked { background: #2f78d6; color: #ffffff; }");
        group->addButton(button, i);
        barLayout->addWidget(button, 0, Qt::AlignVCenter);
        button->setChecked(i == m_view);
    }
    connect(group, &QButtonGroup::idClicked, this, [this](int id) {
        m_view = static_cast<View>(id);
        QSettings().setValue(kSettingsViewKey, id);
        rebuildView();
    });
    auto barRow = new QHBoxLayout();
    barRow->addStretch();
    barRow->addWidget(bar);
    barRow->addStretch();
    layout->addLayout(barRow);

    m_viewHost = new QWidget(content);
    m_viewLayout = new QVBoxLayout(m_viewHost);
    m_viewLayout->setContentsMargins(0, 8, 0, 0);
    layout->addWidget(m_viewHost);

    auto checksTitle = new QLabel("Kontroly", content);
    checksTitle->setStyleSheet("font-size: 13px; font-weight: 600; margin-top: 10px;");
    layout->addWidget(checksTitle);
    m_checksHost = new QWidget(content);
    m_checksLayout = new QVBoxLayout(m_checksHost);
    m_checksLayout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_checksHost);
    layout->addStretch(1);
    scroll->setWidget(content);

    for (ScenarioWidget *scenario : m_scenarios) {
        connect(scenario, &ScenarioWidget::changed, this, &KontrolaWidget::scheduleRefresh);
    }
}

void KontrolaWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (m_dirty) refresh();
}

void KontrolaWidget::scheduleRefresh() {
    m_dirty = true;
    if (!isVisible() || m_refreshQueued) return;
    m_refreshQueued = true;
    QTimer::singleShot(0, this, [this] {
        m_refreshQueued = false;
        refresh();
    });
}

void KontrolaWidget::refresh() {
    m_dirty = false;
    m_missingPaths.clear();
    rebuildView();
    rebuildChecks();
    checkMissingFiles();
}

void KontrolaWidget::rebuildView() {
    while (QLayoutItem *item = m_viewLayout->takeAt(0)) {
        if (QWidget *w = item->widget()) w->deleteLater();
        delete item;
    }
    Blocks parts[3];
    qint64 totals[3];
    qint64 axisMs = 0;
    for (int i = 0; i < 3; ++i) {
        parts[i] = m_scenarios[i]->snapshot();
        totals[i] = totalDuration(parts[i]);
        axisMs = std::max(axisMs, totals[i]);
    }

    if (axisMs == 0) {
        auto *empty = new QLabel("Scénáře jsou prázdné — přidejte Pozadí a Spoty na kartách Levá, Pravá a Center.", m_viewHost);
        empty->setStyleSheet("color: #9a9da3;");
        empty->setWordWrap(true);
        m_viewLayout->addWidget(empty);
        return;
    }

    // Časová osa (s názvy, nebo s miniaturami).
    const bool thumbs = m_view == kTimelineThumbs;
    const qint64 longest = std::max({totals[0], totals[1], totals[2]});
    for (int p = 0; p < 3; ++p) {
        auto *row = new QHBoxLayout();
        auto *name = new QLabel(kPartNames[p], m_viewHost);
        name->setFixedWidth(52);
        name->setStyleSheet("color: #6b7280;");
        row->addWidget(name, 0, Qt::AlignTop);
        auto *lane = new LaneTrack(buildSegments(parts[p]), totals[p], axisMs, thumbs, m_viewHost);
        lane->onPicked = [this](const QString &path) { emit mediaPicked(path); };
        row->addWidget(lane, 1);
        const bool ok = totals[p] == longest;
        auto *total = new QLabel(QString("%1 %2").arg(secondsText(totals[p]), ok ? "✓" : "✗"), m_viewHost);
        total->setFixedWidth(90);
        total->setAlignment(Qt::AlignRight | Qt::AlignTop);
        total->setStyleSheet(QString("font-weight: 600; color: %1;").arg(ok ? "#2fa77a" : "#c0392b"));
        row->addWidget(total, 0, Qt::AlignTop);
        auto *host = new QWidget(m_viewHost);
        host->setLayout(row);
        row->setContentsMargins(0, 0, 0, 4);
        m_viewLayout->addWidget(host);
    }
    auto *rulerRow = new QHBoxLayout();
    rulerRow->setContentsMargins(60, 0, 98, 0);
    rulerRow->addWidget(new Ruler(axisMs, m_viewHost));
    auto *rulerHost = new QWidget(m_viewHost);
    rulerHost->setLayout(rulerRow);
    m_viewLayout->addWidget(rulerHost);
    auto *hint = new QLabel("Šrafovaná oblast = část je kratší než nejdelší; červená čára = konec playlistu; "
                            "červeně orámovaný Spot přesahuje konec svého Pozadí.", m_viewHost);
    hint->setWordWrap(true);
    hint->setStyleSheet("color: #9a9da3; font-size: 11px;");
    m_viewLayout->addWidget(hint);
}

void KontrolaWidget::rebuildChecks() {
    while (QLayoutItem *item = m_checksLayout->takeAt(0)) {
        if (QWidget *w = item->widget()) w->deleteLater();
        delete item;
    }
    Blocks parts[3];
    qint64 totals[3];
    size_t maxBlocks = 0;
    bool any = false;
    for (int i = 0; i < 3; ++i) {
        parts[i] = m_scenarios[i]->snapshot();
        totals[i] = totalDuration(parts[i]);
        maxBlocks = std::max(maxBlocks, parts[i].size());
        for (const auto &b : parts[i]) any |= b.hasBackground || !b.spots.empty();
    }
    if (!any) {
        auto *empty = new QLabel("Není co kontrolovat — scénáře jsou prázdné.", m_checksHost);
        empty->setStyleSheet("color: #9a9da3;");
        m_checksLayout->addWidget(empty);
        return;
    }

    std::vector<Check> checks = buildChecks(parts, m_missingPaths);

    int errors = 0, warnings = 0;
    for (const Check &c : checks) { if (c.severity == 0) ++errors; else if (c.severity == 1) ++warnings; }

    auto *summary = new QLabel(m_checksHost);
    if (errors == 0 && warnings == 0) {
        summary->setText("Výsledek kontroly: bez chyb");
        summary->setStyleSheet("color: #2fa77a; font-weight: 600;");
    } else {
        summary->setText(QString("Výsledek kontroly: %1 chyb, %2 varování").arg(errors).arg(warnings));
        summary->setStyleSheet(QString("color: %1; font-weight: 600;").arg(errors ? "#c0392b" : "#e2793d"));
    }
    m_checksLayout->addWidget(summary);

    std::stable_sort(checks.begin(), checks.end(), [](const Check &a, const Check &b) { return a.severity < b.severity; });
    for (const Check &c : checks) {
        const char *symbol = c.severity == 0 ? "✗" : (c.severity == 1 ? "⚠" : "✓");
        const char *color = c.severity == 0 ? "#c0392b" : (c.severity == 1 ? "#e2793d" : "#2fa77a");
        auto *row = new QLabel(QString("<span style=\"color:%1; font-weight:700;\">%2</span>&nbsp; %3")
                                   .arg(color, symbol, c.text.toHtmlEscaped()), m_checksHost);
        row->setTextFormat(Qt::RichText);
        row->setWordWrap(true);
        m_checksLayout->addWidget(row);
    }
}

void KontrolaWidget::checkMissingFiles() {
    QStringList paths;
    for (ScenarioWidget *scenario : m_scenarios) {
        for (const auto &b : scenario->snapshot()) {
            if (b.hasBackground && !paths.contains(b.background.path)) paths << b.background.path;
            for (const auto &s : b.spots) if (!paths.contains(s.path)) paths << s.path;
        }
    }
    if (paths.isEmpty()) return;
    const quint64 token = ++m_missingToken;
    auto *watcher = new QFutureWatcher<QStringList>(this);
    connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, token] {
        const QStringList missing = watcher->result();
        watcher->deleteLater();
        if (token != m_missingToken) return;  // mezitím se scénář změnil
        m_missingPaths = missing;
        rebuildChecks();
    });
    // Kontrola existence souborů na pozadí — odpojený síťový disk nesmí zablokovat okno.
    watcher->setFuture(QtConcurrent::run([paths]() {
        QStringList missing;
        for (const QString &path : paths) if (!QFileInfo::exists(path)) missing << path;
        return missing;
    }));
}

QStringList KontrolaWidget::errorMessages() const {
    Blocks parts[3];
    bool any = false;
    QStringList paths;
    for (int i = 0; i < 3; ++i) {
        parts[i] = m_scenarios[i]->snapshot();
        for (const auto &b : parts[i]) {
            any |= b.hasBackground || !b.spots.empty();
            if (b.hasBackground && !paths.contains(b.background.path)) paths << b.background.path;
            for (const auto &sp : b.spots) if (!paths.contains(sp.path)) paths << sp.path;
        }
    }
    QStringList errors;
    if (!any) {
        errors << "Scénáře jsou prázdné — není z čeho video vytvořit.";
        return errors;
    }
    QStringList missing;
    for (const QString &path : paths) if (!QFileInfo::exists(path)) missing << path;
    for (const Check &c : buildChecks(parts, missing)) {
        // Nedostupný soubor je pro kódování chyba (jinak jen varování).
        if (c.severity == 0 || (c.severity == 1 && c.text.contains("není dostupný"))) errors << c.text;
    }
    return errors;
}
