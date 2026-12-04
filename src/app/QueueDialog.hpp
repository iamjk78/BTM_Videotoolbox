#pragma once

#include <QDialog>
#include <QImage>
#include <QString>
#include <vector>

class QListWidget;
class QPushButton;

// Samostatné (nemodální) okno se seznamem obrázků čekajících ve frontě na
// převod na video (task #15) — náhled + shrnutí nastavení na položku,
// možnost odebrání před spuštěním. Spuštění fronty zůstává na tlačítku
// "Zpracovat frontu" na ImageToVideoPage, tohle okno frontu jen zobrazuje
// a spravuje.
class QueueDialog : public QDialog {
    Q_OBJECT

public:
    struct Item {
        QImage thumbnail;
        QString summary;
    };

    explicit QueueDialog(QWidget *parent = nullptr);

    void setItems(const std::vector<Item> &items);

signals:
    void removeRequested(int index);
    void clearAllRequested();

protected:
    // Explicitní zavření na Esc — dialog je nemodální, takže se nedá
    // spoléhat na to, že zděděné QDialog chování (Esc → reject()) vždy
    // dostane fokus (stejný důvod jako u EncodeProgressDialog::reject()).
    void keyPressEvent(QKeyEvent *event) override;

    // Nemodální okno by jinak mohlo zůstat tiše otevřené v pozadí, když na
    // něj uživatel přestane klikat (např. klikne zpátky do hlavního okna
    // appky nebo přepne na jinou appku) — zavřít ho hned, jak přestane být
    // aktivní.
    void changeEvent(QEvent *event) override;

private:
    QListWidget *m_list = nullptr;
    QPushButton *m_removeBtn = nullptr;
    QPushButton *m_clearAllBtn = nullptr;
};
