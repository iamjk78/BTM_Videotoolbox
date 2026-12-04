#pragma once

#include <QKeyEvent>
#include <QMouseEvent>
#include <QRect>
#include <QString>
#include <QWheelEvent>
#include <QWidget>
#include <functional>
#include <vector>

class QFrame;
class QLabel;
class QPushButton;
class QTimer;

// Jeden krok interaktivního průvodce kartou.
struct GuideStep {
    QString title;
    QString text;                        // HTML (jako QLabel)
    // Prvek, který se zvýrazní — voláním až při zobrazení kroku (prvek může vzniknout
    // nebo být zobrazený až později). Prázdné / nullptr / skrytý prvek = bublina uprostřed.
    std::function<QWidget *()> target;
    std::function<void()> onEnter;       // příprava stavu stránky (přepnutí záložky…)
    // Prázdné = lze pokračovat hned. Jinak "Další" čeká, až vrátí true (uživatel má
    // něco udělat); průvodce to sleduje sám, stránka nemusí nic signalizovat.
    std::function<bool()> ready;
    QString waitHint;                    // co má uživatel udělat, dokud ready() nevrací true
    bool autoAdvance = false;            // po splnění ready() jít na další krok sám
    bool allowInteraction = false;       // zvýrazněný prvek jde ovládat (jinak je celé okno zamčené)
    QString actionLabel;                 // volitelné tlačítko v bublině (např. "Vložit ukázkový obrázek")
    std::function<void()> action;
};

// Interaktivní průvodce: zatmí okno, zvýrazní jeden ovládací prvek stránky a vedle něj
// ukáže bublinu s popisem a tlačítky Zpět / Další / Zavřít. Kroky definuje stránka
// (seznam GuideStep), tahle třída je společná pro všechny karty.
//
// Overlay je potomek HLAVNÍHO OKNA (ne stránky), aby mohl zvýraznit i prvky mimo ni
// (např. pool médií v pravém dokovacím sloupci). Zaniká sám po skončení průvodce i se
// zánikem stránky.
class GuideOverlay : public QWidget {
    Q_OBJECT

public:
    GuideOverlay(QWidget *page, std::vector<GuideStep> steps, std::function<void()> onFinished = {});

    void start();

signals:
    void finished();

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override { event->accept(); }
    void mouseReleaseEvent(QMouseEvent *event) override { event->accept(); }
    void wheelEvent(QWheelEvent *event) override { event->accept(); }
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showStep(int index);
    void relayout();
    void finish();
    void next();
    void back();
    QWidget *resolveTarget() const;
    bool stepReady() const;

    QWidget *m_page;
    std::vector<GuideStep> m_steps;
    std::function<void()> m_onFinished;
    int m_index = -1;
    bool m_needsScroll = false;
    bool m_advanced = false;   // autoAdvance se u kroku provede jen jednou
    QRect m_hole;              // zvýrazněná oblast (prázdná = bez zvýraznění)

    QFrame *m_bubble = nullptr;
    QLabel *m_counter = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_text = nullptr;
    QLabel *m_hint = nullptr;
    QPushButton *m_action = nullptr;
    QPushButton *m_backBtn = nullptr;
    QPushButton *m_nextBtn = nullptr;
    QPushButton *m_closeBtn = nullptr;
    QTimer *m_tick = nullptr;
};
