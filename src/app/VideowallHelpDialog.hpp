#pragma once

#include <QDialog>

// Nápověda ke kartě "Videowall 2×2" — stejná šablona jako
// VideoMergeHelpDialog/VideoToH26xHelpDialog (úvod + glosář s
// doporučenými hodnotami), ať je styl nápovědy jednotný napříč nástroji.
class VideowallHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit VideowallHelpDialog(QWidget *parent = nullptr);
};
