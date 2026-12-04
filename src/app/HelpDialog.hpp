#pragma once

#include <QDialog>

// Modální okno s laicky psanou nápovědou: k čemu aplikace slouží, podporované
// formáty, jak funguje porovnávání a co znamenají výsledky.
class HelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit HelpDialog(QWidget *parent = nullptr);
};
