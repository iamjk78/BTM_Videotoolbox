#pragma once

#include <QDialog>

// Nápověda ke kartě "Převod videa do H264/H265" — stejná šablona jako
// ExploreVideoHelpDialog (úvod + glosář s doporučenými hodnotami), ať je
// styl nápovědy jednotný napříč nástroji.
class VideoToH26xHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit VideoToH26xHelpDialog(QWidget *parent = nullptr);
};
