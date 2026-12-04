#pragma once

#include "../core/VideoMetadata.hpp"
#include <QWidget>
#include <vector>

class QLabel;
class QGridLayout;
class HoverInfoLabel;

// Doplňkové technické informace o videu pro kartu "Prozkoumat video" —
// zobrazené pod sliderem, pod nadpisem "Doplňkové informace" (viz
// ExploreVideoPage). Profil/level, GOP, CFR/VFR, faststart, barevný
// prostor, poměr stran, rotace, audio kanály, velikost souboru, počet
// stop — vše, co jde nad rámec základních polí ve VideoAnalysisPanel.
class VideoExtraInfoPanel : public QWidget {
    Q_OBJECT

public:
    explicit VideoExtraInfoPanel(QWidget *parent = nullptr);

    void setMetadata(const VideoMetadata &meta);
    void clear();

private:
    void createLayout();

    HoverInfoLabel *m_aspectRatioLabel = nullptr;
    HoverInfoLabel *m_frameRateModeLabel = nullptr;
    HoverInfoLabel *m_gopLabel = nullptr;
    HoverInfoLabel *m_profileLevelLabel = nullptr;
    HoverInfoLabel *m_maxConsecutiveBFramesLabel = nullptr;
    HoverInfoLabel *m_pixelFormatLabel = nullptr;
    HoverInfoLabel *m_containerBitrateLabel = nullptr;
    HoverInfoLabel *m_colorLabel = nullptr;
    HoverInfoLabel *m_rotationLabel = nullptr;
    HoverInfoLabel *m_fileSizeLabel = nullptr;
    HoverInfoLabel *m_fastStartLabel = nullptr;
    HoverInfoLabel *m_streamCountLabel = nullptr;
    HoverInfoLabel *m_audioChannelsLabel = nullptr;

    // Volné metadata tagy (encoder, autor, datum vytvoření…) — zobrazí se
    // jen ty, které se u konkrétního souboru podařilo vyčíst (#25-doplněk).
    // Vytváří/ruší se dynamicky při každém setMetadata(), ne předem jako
    // pevná sada labelů výš, protože se liší soubor od souboru.
    QGridLayout *m_grid = nullptr;
    int m_fixedRowCount = 0;
    std::vector<QLabel *> m_dynamicTagLabels;
};
