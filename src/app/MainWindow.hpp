#pragma once

#include <QMainWindow>

class QStackedWidget;
class QCloseEvent;
class SystemUsageBar;
class QTimer;
class FileHistoryDialog;
class UpdateChecker;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    // Uloží velikost/pozici okna do QSettings, ať appka příště naskočí
    // ve stejném stavu, v jakém ji uživatel naposledy zavřel.
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onToolRequested(const QString &id, const QString &title);

private:
    QWidget *createToolPage(const QString &id);

    // Vytvoří stránku nástroje a zapojí její backRequested na návrat na
    // launcher (index 0) + zánik stránky; u stránek s frontou
    // (QueuedWorkPage) se návrat nejdřív potvrzuje přes
    // confirmDiscardQueue(). Jedna šablona místo devíti copy-paste bloků
    // v createToolPage().
    template <typename PageT>
    QWidget *makeToolPage();

    // Pokud `page` má rozpracovanou frontu (QueuedWorkPage), zeptá se přes
    // QMessageBox, jestli ji uživatel opravdu chce zahodit — Ano frontu
    // vyprázdní a vrátí true (lze pokračovat v odchodu/zavření), Ne vrátí
    // false. Stránky bez fronty (dynamic_cast selže) vždy vrátí true.
    bool confirmDiscardQueue(QWidget *page);

    // Šířka okna: širší pro launcher (4 dlaždice), užší pro stránky nástrojů.
    void applyContentWidth(int width);

    QWidget *m_leftColumn = nullptr;
    QStackedWidget *m_stack = nullptr;
    SystemUsageBar *m_usageBar = nullptr;
    QTimer *m_usageTimer = nullptr;
    FileHistoryDialog *m_historyDialog = nullptr;
    UpdateChecker *m_updateChecker = nullptr;

    // Instalátor aktualizace už běží jako samostatný proces a přepisuje
    // soubory appky — closeEvent() se od téhle chvíle nesmí na nic ptát
    // ani zavření odmítnout. Na frontu se appka ptá dřív, ještě před
    // zahájením stahování (viz handler updateAvailable).
    bool m_installerRunning = false;
};
