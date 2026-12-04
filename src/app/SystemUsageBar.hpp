#pragma once

#include "../core/SystemUsageMonitor.hpp"
#include <QWidget>

class QLabel;
class QPushButton;
class QCheckBox;

// Tenký persistentní pruh nad obsahem appky (viz MainWindow) — ukazuje
// aktuální celosystémové CPU vytížení, RAM appky a (na macOS) tepelný
// stav systému. Barva CPU čísla se
// mění podle prahů (#26): do 50 % zelená, 50–75 % oranžová, nad 75 %
// červená. RAM (#27) je vždy prostý text bez barvy. Tlačítko historie
// souborů (#30) je tu taky — historie je průřezová napříč nástroji,
// stejně jako tenhle pruh. Totéž platí pro zaškrtávátko "Otevřít složku
// po vytvoření" a tlačítko "Otevřít cílovou složku" — jeden sdílený
// vypínač/zkratka pro všechny nástroje, ne stránkové nastavení.
class SystemUsageBar : public QWidget {
    Q_OBJECT

public:
    explicit SystemUsageBar(QWidget *parent = nullptr);

public slots:
    // Zavolá se z QTimer v MainWindow jednou za sekundu.
    void refresh();

    // MainWindow volá při každém přepnutí stránky (m_stack::currentChanged)
    // — zaškrtávátko i tlačítko dávají smysl jen na stránkách s cílovou
    // složkou (OutputFolderPage), jinde (launcher, Prozkoumat video,
    // Porovnání videí…) se rovnou schovají, ne jen zašediví.
    void setOutputControlsVisible(bool visible);

signals:
    void historyRequested();

    // Kliknutí na "Otevřít cílovou složku" — MainWindow zjistí aktuální
    // stránku (dynamic_cast na OutputFolderPage) a otevře její složku.
    void openCurrentOutputFolderRequested();

private:
    QLabel *m_cpuLabel = nullptr;
    QLabel *m_ramLabel = nullptr;
    QLabel *m_thermalLabel = nullptr;
    QPushButton *m_historyBtn = nullptr;
    QCheckBox *m_openFolderCheck = nullptr;
    QPushButton *m_openFolderNowBtn = nullptr;

    // Vlastní měřič — CPU % se počítá z rozdílu proti předchozímu vzorku,
    // takže si stav drží tenhle pruh, ne skryté statiky v měřiči.
    SystemUsageMonitor m_monitor;
};
