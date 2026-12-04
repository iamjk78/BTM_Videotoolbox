#pragma once

#include <QDialog>

// Nápověda ke kartě "Video na GIF" — stejná šablona jako
// VideoMergeHelpDialog/ExploreVideoHelpDialog (úvod + glosář s
// doporučenými hodnotami), ať je styl nápovědy jednotný napříč nástroji.
class GifHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit GifHelpDialog(QWidget *parent = nullptr);
};
