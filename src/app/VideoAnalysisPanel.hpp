#pragma once

#include "../core/VideoMetadata.hpp"
#include <QWidget>

class HoverInfoLabel;

// Základní panel technických informací o videu pro kartu "Prozkoumat
// video" — vedle náhledu videa, nad sliderem. Stejná sada polí jako
// MetadataPanel (Porovnání videí), ale samostatná třída, ať se žádná
// budoucí úprava jedné karty nepromítne do druhé. Rozšířené informace
// (profil/level, GOP, barevný prostor…) jsou ve VideoExtraInfoPanel
// pod sliderem.
class VideoAnalysisPanel : public QWidget {
    Q_OBJECT

public:
    explicit VideoAnalysisPanel(QWidget *parent = nullptr);

    void setMetadata(const VideoMetadata &meta);
    void clear();

private:
    void createLayout();

    HoverInfoLabel *m_nameLabel = nullptr;
    HoverInfoLabel *m_resolutionLabel = nullptr;
    HoverInfoLabel *m_durationLabel = nullptr;
    HoverInfoLabel *m_fpsLabel = nullptr;
    HoverInfoLabel *m_codecLabel = nullptr;
    HoverInfoLabel *m_bitrateLabel = nullptr;
    HoverInfoLabel *m_audioLabel = nullptr;
};
