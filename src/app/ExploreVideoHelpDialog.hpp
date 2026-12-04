#pragma once

#include <QDialog>

// Nápověda ke kartě "Prozkoumat video" — úvod (k čemu nástroj slouží) a
// slovníček vysvětlující jednotlivé technické údaje laicky, včetně
// doporučené hodnoty pro nasazení v CMS/na mediaplayerech.
class ExploreVideoHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit ExploreVideoHelpDialog(QWidget *parent = nullptr);
};
