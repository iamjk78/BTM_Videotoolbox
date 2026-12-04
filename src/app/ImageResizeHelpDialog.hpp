#pragma once

#include <QDialog>

// Nápověda ke kartě "Zmenšení obrázků" — stejná šablona jako
// GifHelpDialog/ExploreVideoHelpDialog (úvod + glosář s doporučenými
// hodnotami), ať je styl nápovědy jednotný napříč nástroji.
class ImageResizeHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit ImageResizeHelpDialog(QWidget *parent = nullptr);
};
