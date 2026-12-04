#pragma once

#include <QDialog>

// Seznam novinek/změn appky podle verze — ručně psaný, aktualizuje se při
// každém vydání (na rozdíl od AppHelpDialog, který se prakticky nemění).
class NewsDialog : public QDialog {
    Q_OBJECT

public:
    explicit NewsDialog(QWidget *parent = nullptr);
};
