#pragma once

#include <QDialog>

// Nápověda ke kartě "LED prstenec" — stejná šablona jako
// VideowallHelpDialog/VideoToH26xHelpDialog (úvod + postup + glosář),
// ať je styl nápovědy jednotný napříč nástroji.
class LedRingHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit LedRingHelpDialog(QWidget *parent = nullptr);
};
