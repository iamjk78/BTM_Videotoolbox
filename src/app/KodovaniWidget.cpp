#include "KodovaniWidget.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "ToolbarStyle.hpp"
#include <QComboBox>
#include <QDate>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QJsonArray>
#include <QJsonObject>
#include <QSettings>
#include <QVBoxLayout>
#include <algorithm>

namespace {
constexpr const char *kPartNames[3] = {"Levá", "Pravá", "Center"};
// Výchozí název souboru: pozice bez diakritiky + dnešní datum.
constexpr const char *kPartFileNames[3] = {"Leva", "Prava", "Center"};

constexpr const char *kSettingsNameKeys[3] = {"ledShopfront/encoding/nameLeft",
                                              "ledShopfront/encoding/nameRight",
                                              "ledShopfront/encoding/nameCenter"};
constexpr const char *kSettingsBitrateKey = "ledShopfront/encoding/bitrate";
constexpr const char *kSettingsCodecKey = "ledShopfront/encoding/codec";
constexpr const char *kSettingsAudioKey = "ledShopfront/encoding/audio";
constexpr const char *kSettingsPerformanceKey = "ledShopfront/encoding/performance";
constexpr const char *kSettingsOutputDirKey = "ledShopfront/encoding/outputDir";
constexpr const char *kSettingsExistingFileKey = "ledShopfront/encoding/existingFile";

constexpr int kDefaultBitrateIndex = 3;       // 20 Mbit/s
constexpr int kDefaultCodecIndex = 0;         // H264
constexpr int kDefaultAudioIndex = 0;         // Vypnutý
constexpr int kDefaultPerformanceIndex = 1;   // Šetrný
constexpr int kDefaultExistingFileIndex = 1;  // Přejmenovat (nepřepíše cizí soubor)
constexpr int kComboMinWidth = 190;
}

KodovaniWidget::KodovaniWidget(QWidget *parent)
    : QWidget(parent)
{
    using namespace ToolbarStyle;

    auto outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll);

    auto content = new QWidget;
    auto layout = new QVBoxLayout(content);
    layout->setContentsMargins(16, 12, 16, 12);

    // Názvy výsledných souborů.
    auto namesTitle = new QLabel("Názvy výsledných souborů", content);
    namesTitle->setStyleSheet("font-size: 13px; font-weight: 600;");
    layout->addWidget(namesTitle);
    auto namesGrid = new QGridLayout();
    namesGrid->setHorizontalSpacing(12);
    namesGrid->setVerticalSpacing(8);
    for (int i = 0; i < 3; ++i) {
        m_nameEdits[i] = new QLineEdit(content);
        m_nameEdits[i]->setMinimumWidth(280);
        m_nameEdits[i]->setPlaceholderText(QString("(prázdné = %1)").arg(outputName(i)));
        namesGrid->addWidget(new QLabel(kPartNames[i], content), i, 0);
        namesGrid->addWidget(m_nameEdits[i], i, 1);
    }
    namesGrid->setColumnStretch(2, 1);
    layout->addLayout(namesGrid);
    layout->addSpacing(14);

    // Nastavení kódování.
    auto settingsTitle = new QLabel("Nastavení kódování", content);
    settingsTitle->setStyleSheet("font-size: 13px; font-weight: 600;");
    layout->addWidget(settingsTitle);
    auto grid = new QGridLayout();
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);

    m_bitrateCombo = new QComboBox(content);
    m_bitrateCombo->addItems({"6 Mbit/s", "10 Mbit/s", "15 Mbit/s", "20 Mbit/s", "25 Mbit/s", "40 Mbit/s", "60 Mbit/s"});
    applyComboDefaultHighlight(m_bitrateCombo, kDefaultBitrateIndex);
    m_bitrateCombo->setMinimumWidth(kComboMinWidth);
    grid->addWidget(m_bitrateCombo, 0, 0);
    grid->addWidget(new QLabel("Datový tok", content), 0, 1);

    m_codecCombo = new QComboBox(content);
    m_codecCombo->addItems({"H264", "H265"});
    applyComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);
    m_codecCombo->setMinimumWidth(kComboMinWidth);
    grid->addWidget(m_codecCombo, 1, 0);
    grid->addWidget(new QLabel("Kodek", content), 1, 1);

    m_audioCombo = new QComboBox(content);
    m_audioCombo->addItems({"Vypnutý", "Zvuk pozadí", "Zvuk spotů"});
    applyComboDefaultHighlight(m_audioCombo, kDefaultAudioIndex);
    m_audioCombo->setMinimumWidth(kComboMinWidth);
    grid->addWidget(m_audioCombo, 2, 0);
    grid->addWidget(new QLabel("Zvuk", content), 2, 1);

    m_performanceCombo = new QComboBox(content);
    m_performanceCombo->addItems({"Plný", "Šetrný", "Tichý"});
    applyComboDefaultHighlight(m_performanceCombo, kDefaultPerformanceIndex);
    m_performanceCombo->setMinimumWidth(kComboMinWidth);
    m_performanceCombo->setToolTip(
        "Plný — využije celý procesor, nejrychlejší.\n"
        "Šetrný — polovina jader a nižší priorita, menší zahřívání.\n"
        "Tichý — 2 vlákna, práce na úsporných jádrech na pozadí; nejpomalejší, ale procesor se skoro nezahřívá.");
    grid->addWidget(m_performanceCombo, 3, 0);
    grid->addWidget(new QLabel("Výkon (Šetrný a Tichý snižují zatížení procesoru a zahřívání, výpočet trvá déle)", content), 3, 1);

    m_outputDirCombo = new QComboBox(content);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    grid->addWidget(m_outputDirCombo, 4, 0);
    grid->addWidget(new QLabel("Kam se uloží vytvořené soubory", content), 4, 1);
    m_manageLocationsBtn = new QPushButton("⚙ Spravovat umístění…", content);
    m_manageLocationsBtn->setStyleSheet(compactBtnStyle);
    grid->addWidget(m_manageLocationsBtn, 4, 2);

    m_existingFileCombo = new QComboBox(content);
    m_existingFileCombo->addItems({"Přepsat", "Přejmenovat"});
    applyComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    m_existingFileCombo->setMinimumWidth(kComboMinWidth);
    grid->addWidget(m_existingFileCombo, 5, 0);
    grid->addWidget(new QLabel("Postup v případě existujícího názvu souboru", content), 5, 1);

    grid->setColumnStretch(1, 1);
    layout->addLayout(grid);

    auto resetGroup = makeIsland(content);
    m_resetBtn = new QPushButton("↺ Reset nastavení", content);
    m_resetBtn->setStyleSheet(groupBtnStyle);
    islandLayout(resetGroup)->addWidget(m_resetBtn);
    auto resetRow = new QHBoxLayout();
    resetRow->addWidget(resetGroup);
    resetRow->addStretch();
    layout->addSpacing(10);
    layout->addLayout(resetRow);
    layout->addStretch(1);
    scroll->setWidget(content);

    restoreSettings();

    for (int i = 0; i < 3; ++i) {
        connect(m_nameEdits[i], &QLineEdit::textChanged, this,
            [i](const QString &text) { QSettings().setValue(kSettingsNameKeys[i], text); });
    }
    connect(m_bitrateCombo, &QComboBox::currentIndexChanged, this,
        [](int index) { QSettings().setValue(kSettingsBitrateKey, index); });
    connect(m_codecCombo, &QComboBox::currentIndexChanged, this,
        [](int index) { QSettings().setValue(kSettingsCodecKey, index); });
    connect(m_audioCombo, &QComboBox::currentIndexChanged, this,
        [](int index) { QSettings().setValue(kSettingsAudioKey, index); });
    connect(m_performanceCombo, &QComboBox::currentIndexChanged, this,
        [](int index) { QSettings().setValue(kSettingsPerformanceKey, index); });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) { QSettings().setValue(kSettingsOutputDirKey, m_outputDirCombo->currentData().toString()); });
    connect(m_existingFileCombo, &QComboBox::currentIndexChanged, this,
        [](int index) { QSettings().setValue(kSettingsExistingFileKey, index); });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &KodovaniWidget::onManageOutputLocations);
    connect(m_resetBtn, &QPushButton::clicked, this, &KodovaniWidget::onResetSettings);
}

void KodovaniWidget::restoreSettings() {
    for (int i = 0; i < 3; ++i) {
        m_nameEdits[i]->setText(QSettings().value(kSettingsNameKeys[i]).toString());
    }
    m_bitrateCombo->setCurrentIndex(clampedComboSetting(m_bitrateCombo, kSettingsBitrateKey, kDefaultBitrateIndex));
    m_codecCombo->setCurrentIndex(clampedComboSetting(m_codecCombo, kSettingsCodecKey, kDefaultCodecIndex));
    m_audioCombo->setCurrentIndex(clampedComboSetting(m_audioCombo, kSettingsAudioKey, kDefaultAudioIndex));
    m_performanceCombo->setCurrentIndex(
        clampedComboSetting(m_performanceCombo, kSettingsPerformanceKey, kDefaultPerformanceIndex));
    m_existingFileCombo->setCurrentIndex(
        clampedComboSetting(m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex));
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
}

QJsonObject KodovaniWidget::toJson() const {
    QJsonArray names;
    for (const QLineEdit *edit : m_nameEdits) names.append(edit->text());
    return QJsonObject{{"names", names}, {"bitrate", m_bitrateCombo->currentIndex()},
                       {"codec", m_codecCombo->currentIndex()}, {"audio", m_audioCombo->currentIndex()},
                       {"performance", m_performanceCombo->currentIndex()},
                       {"existingFile", m_existingFileCombo->currentIndex()},
                       {"outputDir", m_outputDirCombo->currentData().toString()}};
}

void KodovaniWidget::fromJson(const QJsonObject &o) {
    // Změny se přes signály propíšou i do QSettings; neplatné indexy se ignorují.
    auto setIndex = [&o](QComboBox *combo, const char *key) {
        const int index = o[key].toInt(-1);
        if (index >= 0 && index < combo->count()) combo->setCurrentIndex(index);
    };
    const QJsonArray names = o["names"].toArray();
    for (int i = 0; i < 3 && i < names.size(); ++i) m_nameEdits[i]->setText(names[i].toString());
    setIndex(m_bitrateCombo, "bitrate");
    setIndex(m_codecCombo, "codec");
    setIndex(m_audioCombo, "audio");
    setIndex(m_performanceCombo, "performance");
    setIndex(m_existingFileCombo, "existingFile");
    const int dir = m_outputDirCombo->findData(o["outputDir"].toString());
    if (dir >= 0) m_outputDirCombo->setCurrentIndex(dir);
}

void KodovaniWidget::onResetSettings() {
    // Změny indexů se přes signály propíšou i do QSettings.
    for (QLineEdit *edit : m_nameEdits) edit->clear();
    m_bitrateCombo->setCurrentIndex(kDefaultBitrateIndex);
    m_codecCombo->setCurrentIndex(kDefaultCodecIndex);
    m_audioCombo->setCurrentIndex(kDefaultAudioIndex);
    m_performanceCombo->setCurrentIndex(kDefaultPerformanceIndex);
    m_outputDirCombo->setCurrentIndex(m_outputDirCombo->findData(QString(OutputLocations::kDownloadsId)));
    m_existingFileCombo->setCurrentIndex(kDefaultExistingFileIndex);
}

void KodovaniWidget::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

QString KodovaniWidget::outputName(int part) const {
    const QString typed = m_nameEdits[part] ? m_nameEdits[part]->text().trimmed() : QString();
    if (!typed.isEmpty()) {
        return typed;
    }
    return QString("%1_%2").arg(kPartFileNames[part], QDate::currentDate().toString("yyyy-MM-dd"));
}

bool KodovaniWidget::useH265() const { return m_codecCombo->currentIndex() == 1; }

int KodovaniWidget::bitrateBps() const {
    constexpr int kMbit[] = {6, 10, 15, 20, 25, 40, 60};
    return kMbit[std::clamp(m_bitrateCombo->currentIndex(), 0, 6)] * 1'000'000;
}

int KodovaniWidget::audioMode() const { return m_audioCombo->currentIndex(); }
int KodovaniWidget::performanceIndex() const { return m_performanceCombo->currentIndex(); }

QString KodovaniWidget::outputDirectory() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

bool KodovaniWidget::overwriteExisting() const { return m_existingFileCombo->currentIndex() == 0; }
