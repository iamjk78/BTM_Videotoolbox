#pragma once

#include <QJsonObject>
#include <QWidget>

class QComboBox;
class QLineEdit;
class QPushButton;

// Karta "Kódování": nastavení výstupu komplexního videa ze scénářů Levá,
// Pravá a Center — názvy výsledných souborů a parametry kódování (datový
// tok, kodek, zvuk, místo uložení, postup při existujícím názvu). Vše se
// pamatuje mezi spuštěními appky.
class KodovaniWidget : public QWidget {
    Q_OBJECT

public:
    explicit KodovaniWidget(QWidget *parent = nullptr);

    // Název výsledného souboru části (0 = Levá, 1 = Pravá, 2 = Center) bez
    // přípony: zadaný text, nebo výchozí "pozice_dnešní datum" (např. Leva_2026-10-22).
    QString outputName(int part) const;

    // Uložení/načtení nastavení kódování do souboru s nastavením Tvorby obsahu.
    QJsonObject toJson() const;
    void fromJson(const QJsonObject &settings);

    // Nastavení kódování pro vytvoření komplexního videa.
    bool useH265() const;
    int bitrateBps() const;
    int audioMode() const;        // 0 = vypnutý, 1 = zvuk Pozadí, 2 = zvuk Spotů
    int performanceIndex() const; // 0 = Plný, 1 = Šetrný, 2 = Tichý
    QString outputDirectory() const;
    bool overwriteExisting() const;

private:
    void restoreSettings();
    void onResetSettings();
    void onManageOutputLocations();

    QLineEdit *m_nameEdits[3] = {};
    QComboBox *m_bitrateCombo = nullptr;
    QComboBox *m_codecCombo = nullptr;
    QComboBox *m_audioCombo = nullptr;
    QComboBox *m_performanceCombo = nullptr;
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetBtn = nullptr;
};
