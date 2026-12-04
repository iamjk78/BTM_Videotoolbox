#pragma once

#include <QWidget>
#include <QImage>
#include <QFutureWatcher>

class QTimer;

// Základ pro dlaždicové ikony s pohyblivou animací. Na rozdíl od
// obyčejného QWidget::paintEvent (vždy na GUI vlákně) se tu samotné
// vykreslení snímku (QPainter na QImage) spouští na worker vlákně přes
// globální QThreadPool — Qt ho tak rozloží mezi dostupná jádra, ne jen
// na jedno GUI vlákno (#33 — 13 dlaždic × vlastní timer zbytečně
// zatěžovalo jen jedno jádro). GUI vlákno pak jen zobrazí hotovou
// bitmapu (levný blit v paintEvent).
//
// Odvozená třída implementuje jen renderFrame() — ten NESMÍ sahat na
// žádný stav widgetu (běží na jiném vlákně), jen počítat z parametrů
// t/size a kreslit do předaného obrázku.
class AnimatedTileIcon : public QWidget {
    Q_OBJECT

public:
    explicit AnimatedTileIcon(QWidget *parent = nullptr);
    ~AnimatedTileIcon() override;

protected:
    // Odvozená třída ji MUSÍ volat ve svém destruktoru: renderovací úloha běží na
    // worker vlákně a volá virtuální renderFrame() — kdyby ještě čekala ve frontě,
    // až by se spustila, měl by už objekt vtable báze ("pure virtual call").
    void stopRendering();

    // t = fáze animace v sekundách od zobrazení widgetu. Volá se na
    // worker vlákně z QThreadPool — žádné QWidget volání (width(),
    // height(), font()…), jen QPainter na přijatý QImage dané size.
    virtual QImage renderFrame(qreal t, QSize size) const = 0;

    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void scheduleNextFrame();

    QTimer *m_timer;
    qreal m_t = 0.0;
    QImage m_currentFrame;
    QFutureWatcher<QImage> m_watcher;
    bool m_renderPending = false;
};
