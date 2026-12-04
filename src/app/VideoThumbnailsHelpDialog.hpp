#pragma once

#include <QDialog>

// Nápověda ke kartě "Náhledy videa" — jak vybrat a uložit konkrétní
// snímek z videa jako JPEG.
class VideoThumbnailsHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit VideoThumbnailsHelpDialog(QWidget *parent = nullptr);
};
