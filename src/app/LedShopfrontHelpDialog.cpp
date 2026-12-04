#include "LedShopfrontHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

LedShopfrontHelpDialog::LedShopfrontHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — LED Shopfront 31051");
    resize(700, 500);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>LED Shopfront 31051</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>Záložky</h2>
<ul>
  <li><b>Vizualizace</b> — tři plochy pro zdrojový obrázek nebo video:
      <b>Levá – HDMI1</b>, <b>Pravá – HDMI2</b> a <b>Center – HDMI3</b>.</li>
  <li><b>Tvorba obsahu</b> — skládání scénářů z poolu médií a vytvoření
      komplexního videa (viz níže).</li>
</ul>

<h2>Vizualizace: vkládání zdrojů</h2>
<p>Do každé plochy jde vložit obrázek nebo video tlačítkem
<b>Vložit soubor</b> u plochy, přetažením myší, nebo kliknutím na prázdnou
plochu. Podporované je <b>pouze rozlišení 3840×2160 px</b> — jiné appka
odmítne a napíše, jaké soubor skutečně má. Videa ze všech ploch se
přehrávají společně tlačítky <b>Přehrát/Pozastavit</b> a <b>Zastavit</b>
a jediným posuvníkem <b>Pozice</b>.</p>

<h2>Vizualizace: vytvoření</h2>
<p>Tlačítko <b>Vytvořit vizualizaci</b> složí ze vložených zdrojů pohled
na celou LED obrazovku kolem vstupu do prodejny (levá část, střední pruh
nad vstupem a pravá část s kruhovými rohy otvoru o poloměru 175 px) a
uloží ji do složky <b>Downloads</b> jako <b>LED_Shopfront_vizualizace.mp4</b>
(1080 px na šířku, H.264). Stačí vložit i jen některé zdroje — prázdné
plochy zůstanou černé. Jsou-li všechny zdroje obrázky, vznikne video
dlouhé 10 s; jinak má délku nejdelšího ze zdrojových videí (kratší video
zůstane na posledním snímku).</p>
<p>Roletka <b>Výkon</b> omezuje zatížení procesoru a zahřívání notebooku:
<b>Plný</b> využije celý procesor, <b>Šetrný</b> polovinu jader s nižší
prioritou a <b>Tichý</b> jen dvě vlákna na pozadí (na Macu na úsporných
jádrech). Výsledek je stejný, jen výpočet trvá déle.</p>

<h2>Tvorba obsahu</h2>
<p>Záložka má podkarty <b>Levá</b>, <b>Pravá</b>, <b>Center</b>,
<b>Kontrola</b> a <b>Kódování</b>. Vpravo je <b>pool médií</b> — společný
seznam zdrojových videí a obrázků pro všechny karty. Tlačítkem
<b>Pool médií</b> (na pravém okraji řádku podkaret) se pool zobrazí nebo skryje;
okno se kvůli němu rozšíří doprava, hlavní část se nemění. Šířku poolu
změníte tažením jeho levého okraje. Soubory se do poolu přidávají tlačítkem
<b>Přidat</b> nebo přetažením, odebírají tlačítkem <b>Odebrat vybrané</b>;
pool jde prohledávat, řadit (A–Z) a pořadí měnit tažením. Seznam se pamatuje
mezi spuštěními; nedostupný soubor je označený výstražnou ikonou. Nad miniaturou
se video přehraje a pravé tlačítko myši nabídne zobrazení souboru ve Finderu/Průzkumníku.</p>

<h3>Scénáře Levá, Pravá a Center</h3>
<p>Scénář se skládá z <b>bloků</b>. Každý blok má jedno <b>Pozadí</b>
(3840×2160 px) a řadu <b>Spotů</b> (1920×1080 nebo 1080×1920 px, ±2 px),
které se přehrávají postupně přes Pozadí. Soubory se do bloku vkládají
přetažením z poolu; přetažením na miniaturu se soubor nahradí, vedle ní se
přidá. Pořadí Spotů změníte tažením miniatury, bloky tlačítky <b>+</b> (nový),
kopie a tažením za úchyt bloku. Spot 1920×1080 se vkládá otočený o 90° po
směru hodinových ručiček. Tlačítko <b>Zkrátit na 10 sekund</b> zkrátí soubor
na prvních 10 s. Soubory musí být dlouhé alespoň 10 s (obrázky se berou jako 10 s).
Spoty delší než Pozadí jsou chyba (červené blikající hlášení). Do karty
<b>Center</b> se Spoty nevkládají.</p>

<h3>Kontrola</h3>
<p>Souhrn všech tří scénářů na společné časové ose, buď s názvy souborů, nebo
s miniaturami (po najetí se video přehraje). Kliknutí na blok nebo miniaturu
zobrazí a označí příslušný soubor v poolu (označená položka má tmavě modrý
rámeček a tučný název). Pod osou jsou kontroly: shodná délka bloků i celkového
času všech tří částí, přesah Spotů přes Pozadí, nedostupné soubory.</p>

<h3>Kódování a vytvoření videa</h3>
<p>Karta <b>Kódování</b> nastavuje názvy výstupních souborů (výchozí
<i>pozice_datum</i>), kodek (H.264/H.265), datový tok, zvuk (vypnutý / zvuk
Pozadí / zvuk Spotů), výkon, složku pro uložení a postup při existujícím
souboru. Tlačítko <b>Vytvořit video</b> nejdřív zkontroluje scénáře
— při chybě je vypíše a nic nekóduje. Jinak postupně vytvoří 4K video (30 fps,
CRF 18, pomalé kódování) pro každou část se scénářem; Spoty jsou umístěné na
pozice jako ve vizualizaci. Tlačítko <b>Vytvořit vizualizaci</b> na této záložce
udělá náhled ze scénářů (soubor <b>Shopfront_vizualizace_datum</b>) se stejnou kontrolou.</p>

<h3>Uložit a Načíst</h3>
<p>Tlačítko <b>Uložit</b> uloží scénáře, obsah poolu a nastavení kódování do
souboru <b>.json</b> (výchozí složka Downloads, název
<i>Shopfront_scenar_datum</i>). Tlačítko <b>Načíst</b> takový soubor načte
a po potvrzení jím <b>nahradí</b> aktuální scénáře, pool i nastavení.
Ukládají se jen cesty k souborům, ne jejich obsah — chybějící soubory appka
po načtení ohlásí.</p>

<hr>
<p style="color:#666;">Tenhle nástroj je součástí <b>BTM Videotoolbox</b>,
vytvořil Jiří Krejčí s pomocí AI Claude.</p>
)HTML").arg(APP_VERSION);

    browser->setHtml(html);

    auto closeBtn = new QPushButton("Zavřít", this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    auto btnRow = new QHBoxLayout();
    btnRow->addStretch();
    btnRow->addWidget(closeBtn);

    auto layout = new QVBoxLayout(this);
    layout->addWidget(browser);
    layout->addLayout(btnRow);
}
