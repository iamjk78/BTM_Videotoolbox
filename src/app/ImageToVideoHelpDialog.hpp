#pragma once

#include <QDialog>

// Modální okno s laicky psanou nápovědou k nástroji "Obrázek na video" —
// stejný vzor jako HelpDialog (karta Porovnání videí).
class ImageToVideoHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit ImageToVideoHelpDialog(QWidget *parent = nullptr);
};
