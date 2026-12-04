#pragma once

#include "../core/ComparisonReport.hpp"
#include <QWidget>
#include <QTextEdit>
#include <QLabel>
#include <QPixmap>

class ComparisonPanel : public QWidget {
    Q_OBJECT

public:
    explicit ComparisonPanel(QWidget *parent = nullptr);

    void setReport(const ComparisonReport &report);
    void clear();

    // Widget, na který má smysl scrollnout po dokončení porovnání — náhled
    // rozdílů, pokud je vidět, jinak aspoň slovní verdikt. Používá
    // ComparisonPage k ensureWidgetVisible() na okolní QScrollArea.
    QWidget *mostRelevantWidget() const;

    bool eventFilter(QObject *obj, QEvent *event) override;

private slots:
    void onBlinkTimer();

private:
    void createLayout();
    void startBlink();

    QLabel *m_resultLabel = nullptr;
    QLabel *m_verdictLabel = nullptr;
    QLabel *m_durationNoteLabel = nullptr;
    QLabel *m_resolutionNoteLabel = nullptr;
    QLabel *m_thumbCaption = nullptr;
    QLabel *m_thumb = nullptr;

    QTimer *m_blinkTimer = nullptr;
    bool m_showHighlighted = true;  // true = zvýrazněné (s red pixely), false = originál
    QPixmap m_thumbHighlighted;      // Se zvýrazněnými pixely
    QPixmap m_thumbOriginal;         // Bez zvýraznění

    // Celý frame pro zoom dialog — obě verze (šedá a červená)
    std::vector<uint8_t> m_fullFrameGray;
    std::vector<uint8_t> m_fullFrameRed;
};
