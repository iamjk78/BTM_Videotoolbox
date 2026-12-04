#pragma once

#include <QDialog>

class QProgressBar;
class QLabel;
class QPushButton;
class QShortcut;

// Modální dialog průběhu zpracování — sdílený napříč všemi nástroji
// appky (obrázek na video, převod videa, spojování, videowall, zkrácení/
// prodloužení, video na GIF, zmenšení obrázků), na rozdíl od
// QProgressDialog navíc umí tlačítko Pozastavit/Pokračovat a zobrazuje
// odhad zbývajícího času a pozici ve frontě (N/M).
class EncodeProgressDialog : public QDialog {
    Q_OBJECT

public:
    // actionLabel — co se skutečně děje, v 1. osobě jednotného čísla bez
    // tečky na konci (např. "Vytvářím GIF", "Spojuji videa", "Zmenšuji
    // obrázek") — použije se jako titulek okna i stavový text (s "…" a
    // případnou pozicí ve frontě). Volající si ho musí zvolit explicitně,
    // žádná výchozí hodnota — jinak by se stavová hláška tiše nehodila
    // k tomu, co nástroj doopravdy dělá.
    explicit EncodeProgressDialog(const QString &actionLabel, QWidget *parent = nullptr);

public slots:
    void setProgress(int percent, qint64 etaMs, int jobIndex, int jobCount);
    void setPaused(bool isPaused);

signals:
    void cancelRequested();
    void pauseToggleRequested();

protected:
    // Esc/zavření okna musí projít stejnou cestou jako tlačítko Zrušit —
    // dialog se skutečně zavře až po allFinished (viz ImageToVideoPage).
    void reject() override;

private:
    QString m_actionLabel;
    QProgressBar *m_progressBar = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_etaLabel = nullptr;
    QPushButton *m_pauseBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    QShortcut *m_pauseShortcut = nullptr;
};
