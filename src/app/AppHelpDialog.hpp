#pragma once

#include <QDialog>

// Obecná nápověda k appce jako celku (portál, dlaždice, klávesové zkratky) —
// na rozdíl od HelpDialog, který popisuje konkrétní nástroj (Porovnání videí).
class AppHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit AppHelpDialog(QWidget *parent = nullptr);
};
