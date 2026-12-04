#pragma once

#include <QStringList>
#include <QWidget>

class QButtonGroup;
class QLabel;
class QVBoxLayout;
class ScenarioWidget;

// Karta "Kontrola": souhrn scénářů z karet Levá, Pravá a Center — co se kdy
// přehrává (společná časová osa, volitelně s přehrávatelnými miniaturami)
// a kontroly: shoda času v každém bloku i celkového
// času mezi třemi částmi, přesah Spotů přes Pozadí, nedostupné soubory.
class KontrolaWidget : public QWidget {
    Q_OBJECT

public:
    // `scenarios` v pořadí Levá, Pravá, Center.
    explicit KontrolaWidget(ScenarioWidget *left, ScenarioWidget *right, ScenarioWidget *center,
                            QWidget *parent = nullptr);

    // Chyby, které brání vytvoření komplexního videa (přesah Spotů, rozdílné časy
    // částí, chybějící Pozadí, nedostupné soubory…); prázdný seznam = lze vytvořit.
    // Existenci souborů kontroluje synchronně.
    QStringList errorMessages() const;

signals:
    // Klik na soubor v časové ose — má se zobrazit a označit v poolu.
    void mediaPicked(const QString &path);

protected:
    void showEvent(QShowEvent *event) override;

private:
    enum View { kTimeline = 0, kTimelineThumbs = 1 };

    void scheduleRefresh();
    void refresh();
    void rebuildView();
    void rebuildChecks();
    void checkMissingFiles();

    ScenarioWidget *m_scenarios[3];
    View m_view = kTimeline;
    bool m_dirty = true;
    bool m_refreshQueued = false;

    QVBoxLayout *m_viewLayout = nullptr;
    QVBoxLayout *m_checksLayout = nullptr;
    QWidget *m_viewHost = nullptr;
    QWidget *m_checksHost = nullptr;
    QStringList m_missingPaths;
    quint64 m_missingToken = 0;  // zahodí výsledek zastaralé kontroly souborů
};
