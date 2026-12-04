#pragma once

#include <QDialog>

class QTableWidget;
class QLineEdit;
class QPushButton;

// Panel s historií vytvořených souborů (#30) — hledání podle názvu,
// nástroje nebo data, řazení kliknutím na záhlaví sloupce, otevření
// ve Finderu/Průzkumníku.
class FileHistoryDialog : public QDialog {
    Q_OBJECT

public:
    explicit FileHistoryDialog(QWidget *parent = nullptr);

protected:
    // MainWindow drží jednu instanci dialogu a jen ji znovu zobrazuje —
    // bez tohohle by seznam zůstal takový, jaký byl při prvním otevření,
    // a mezitím vytvořené soubory by v něm chyběly.
    void showEvent(QShowEvent *event) override;

private slots:
    void onFilterChanged();
    void onOpenSelected();
    void onClearHistory();

private:
    void reloadData();

    // "Odstranit historii" nemá smysl, když je historie prázdná.
    void updateClearButtonState();

    QTableWidget *m_table = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QPushButton *m_clearBtn = nullptr;
};
