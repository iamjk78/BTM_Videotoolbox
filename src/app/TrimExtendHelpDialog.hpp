#pragma once

#include <QDialog>

// Nápověda ke kartě "Zkrácení a prodloužení videa" — stejná šablona
// jako VideoToH26xHelpDialog (úvod + glosář s doporučenými hodnotami).
class TrimExtendHelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit TrimExtendHelpDialog(QWidget *parent = nullptr);
};
