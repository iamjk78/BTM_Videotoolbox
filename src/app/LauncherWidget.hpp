#pragma once

#include <QWidget>
#include <QString>
#include <vector>

// Hlavní nabídka appky — grid dlaždic nástrojů. Datově řízené (CardDef),
// ne ručně psané widgety pro každou kartu.
//
// Klávesové zkratky: písmeno A odpovídá první kartě, B druhé atd. (26
// písmen abecedy pokryje i budoucí karty bez omezení, na rozdíl od
// číslic 0-9).
class LauncherWidget : public QWidget {
    Q_OBJECT

public:
    struct CardDef {
        QString id;
        QString emoji;
        QString title;
        QString subtitle;
        bool available;
    };

    explicit LauncherWidget(QWidget *parent = nullptr);

signals:
    // id odpovídá CardDef::id — MainWindow podle něj rozhodne, kam navigovat.
    // title je CardDef::title — MainWindow ho zobrazí v titulku okna, ať je
    // vždy dopředu vidět, ve které dlaždici uživatel právě je.
    void toolRequested(const QString &id, const QString &title);

    // Ruční kliknutí na "⬆️ Aktualizace" — MainWindow vlastní UpdateChecker
    // a řeší i výsledné dialogy, LauncherWidget o něm nic neví.
    void updateCheckRequested();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void onCheckUpdates();
    void onShowNews();
    void onShowHelp();
    void onShowContact();

private:
    static std::vector<CardDef> buildCards();

    std::vector<CardDef> m_cards;
};
