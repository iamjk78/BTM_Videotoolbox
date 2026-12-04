#pragma once

#include "../core/VideoMetadata.hpp"
#include <QWidget>
#include <QLabel>
#include <QString>
#include <QTimer>

class MetadataPanel : public QWidget {
    Q_OBJECT

public:
    explicit MetadataPanel(QWidget *parent = nullptr);

    void setMetadata(const VideoMetadata &meta);
    void clear();

    // Červeně podbarví řádky, jejichž hodnota se u druhého videa liší.
    void setMismatch(bool resolution, bool duration, bool fps, bool codec, bool audio);

    // Zapne blikání (střídá černou a červenou) u údaje o délce, pokud se liší
    // od standardního spotu (10 s), a zvlášť u počtu snímků, pokud se liší
    // od 300. Vypnuto ve výchozím stavu — je to jen pro karty, kde je přesná
    // délka spotu klíčová; nekombinovat se setMismatch() (červené pozadí).
    void setBlinkOnDeviation(bool enable);

private:
    void createLayout();
    void renderDuration();
    void updateBlinkTimer();

    QLabel *m_nameLabel = nullptr;
    QLabel *m_resolutionLabel = nullptr;
    QLabel *m_durationLabel = nullptr;
    QLabel *m_fpsLabel = nullptr;
    QLabel *m_codecLabel = nullptr;
    QLabel *m_bitrateLabel = nullptr;
    QLabel *m_fileSizeLabel = nullptr;
    QLabel *m_audioLabel = nullptr;

    bool m_blinkEnabled = false;
    bool m_blinkRed = false;
    bool m_durationDeviates = false;
    bool m_framesDeviate = false;
    QString m_durationText;  // hodnota délky včetně případné poznámky
    QString m_framesText;    // počet snímků včetně případné poznámky, prázdné = neznámý
    QTimer *m_blinkTimer = nullptr;
};
