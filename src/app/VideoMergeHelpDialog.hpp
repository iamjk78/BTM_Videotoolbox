#pragma once

#include <QDialog>

// Nápověda ke kartě "Spojování videí" — stejná šablona jako
// VideoToH26xHelpDialog/ExploreVideoHelpDialog (úvod + glosář s
// doporučenými hodnotami), ať je styl nápovědy jednotný napříč nástroji.
class VideoMergeHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit VideoMergeHelpDialog(QWidget *parent = nullptr);
};
