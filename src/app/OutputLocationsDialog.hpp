#pragma once

#include <QDialog>

class QListWidget;
class QPushButton;

// Správa vlastních cílových umístění pro ukládání výstupních souborů —
// otevírá se z libovolné nástrojové stránky tlačítkem "Spravovat
// umístění" vedle roletky "Kam se uloží…". Nezná stránku, která ji
// otevřela; volající si po zavření dialogu sám znovu naplní svůj combo
// (viz OutputLocations::populateOutputDirCombo).
class OutputLocationsDialog : public QDialog {
    Q_OBJECT

public:
    explicit OutputLocationsDialog(QWidget *parent = nullptr);

private slots:
    void onAddLocation();
    void onRemoveSelected();

private:
    void reloadList();
    void updateRemoveButtonState();

    QListWidget *m_list = nullptr;
    QPushButton *m_removeBtn = nullptr;
};
