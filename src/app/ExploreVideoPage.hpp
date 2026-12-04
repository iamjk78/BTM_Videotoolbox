#pragma once

#include "../core/VideoMetadata.hpp"
#include <QWidget>
#include <QImage>
#include <QString>
#include <QStringList>
#include <vector>

class VideoPlayerWidget;
class VideoAnalysisPanel;
class VideoExtraInfoPanel;
class SimpleSlider;
class QPushButton;
class QScrollArea;
class QLabel;
class QListWidget;
class QListWidgetItem;

// Stránka nástroje "Prozkoumat video" — načte jeden nebo víc videosouborů
// najednou, ukáže technické informace vybraného, umožní přehrání a
// scrubbing sliderem. Účel: rychle ověřit, jestli je video vhodné pro
// CMS, nebo se musí upravit — čistý prohlížeč, žádné nastavení výstupu
// ani fronta (na rozdíl od dávkových nástrojů appky).
class ExploreVideoPage : public QWidget {
    Q_OBJECT

public:
    explicit ExploreVideoPage(QWidget *parent = nullptr);

signals:
    void backRequested();

private slots:
    void onAddVideos();
    void onPlayPause();
    void onStop();
    void onShowHelp();
    void startGuide();
    void onRemoveSelectedSource();
    void onSourceRowClicked(QListWidgetItem *item);

private:
    struct ExploreSource {
        QString path;
        VideoMetadata meta;
        QImage thumbnail;
    };

    void createLayout();
    void setupConnections();
    void refreshSourceList();
    void openNextPendingPath();

    VideoPlayerWidget *m_player = nullptr;
    VideoAnalysisPanel *m_metadata = nullptr;
    VideoExtraInfoPanel *m_extraInfo = nullptr;
    QLabel *m_extraInfoHeading = nullptr;

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_openBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;

    SimpleSlider *m_seekSlider = nullptr;
    QWidget *m_seekRow = nullptr;  // popisek + posuvník, skrytý dokud není video
    QScrollArea *m_scrollArea = nullptr;

    std::vector<ExploreSource> m_sources;
    QStringList m_pendingAddPaths;

    QWidget *m_sourceListContainer = nullptr;
    QListWidget *m_sourceList = nullptr;
    QPushButton *m_removeSourceBtn = nullptr;

    bool m_isPlaying = false;
};
