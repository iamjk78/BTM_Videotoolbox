#include "VideoThumbnailsHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

VideoThumbnailsHelpDialog::VideoThumbnailsHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Náhledy videa");
    resize(700, 700);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Náhledy videa</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Náhledy videa" vybere konkrétní snímek z videa a uloží ho jako
samostatný obrázek JPEG — typicky pro náhledovou dlaždici v CMS, plakát
k videu apod. Na rozdíl od ostatních nástrojů appky žádná fronta —
uložení je okamžitá akce, jeden klik rovnou vytvoří hotový soubor.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Vložte jedno nebo víc videí najednou tlačítkem <b>Vložit videa</b>
      (dialog pro výběr souborů umí označit víc souborů zároveň), nebo
      je <b>přetáhněte myší</b> do plochy náhledu. Vložená videa se
      zobrazí v seznamu pod náhledem — klik na položku ho zobrazí a
      zpřístupní jeho vlastní název výstupního souboru.</li>
  <li>Tlačítky <b>Přehrát/Pozastavit</b> a <b>Zastavit</b> a posuvníkem
      <b>Pozice</b> najděte snímek, který chcete uložit — Zastavit
      přehrávání pozastaví a přetočí zpátky na začátek. Roletka
      <b>Otočení uloženého snímku</b> otočí náhled i výstup zároveň (video
      samo natočené nezůstane, jen appka ho tak zobrazí a uloží).</li>
  <li>Nastavte <b>velikost obrázku</b> a <b>kvalitu JPEG</b>, <b>kam se
      uloží</b> a co dělat, pokud soubor se stejným názvem už existuje —
      tlačítkem <b>⚙ Spravovat umístění…</b> lze přidat i vlastní cílové
      složky a později je zase odebrat. Název souboru jde v poli
      <b>Název souboru</b> i ručně upravit — koncovka <b>.jpg</b> se
      doplní automaticky, pokud ji nenapíšete.</li>
  <li>Tlačítko <b>Uložit snímek</b> rovnou vytvoří hotový soubor, appka
      pošle systémovou notifikaci a otevře na něm Finder/Průzkumník
      (pokud je to zapnuté v horním pruhu appky — viz Nápověda
      BTM Videotoolbox).</li>
</ol>

<h2>Slovníček</h2>
<ul>
  <li><b>Velikost obrázku</b> — cílový rámeček, do kterého se snímek
      zmenší (poměr stran obrazu se zachová, appka nikdy neroztáhne ani
      neořízne). U videa <b>na výšku</b> (po otočení) appka rámeček
      automaticky prohodí, ať se využije naplno — roletka rovnou ukazuje
      <b>skutečný</b> výsledný rozměr pro aktuální zdroj a jeho otočení.
      Doporučeno <b>351×200 px</b> — stejná velikost, jakou appka BTM
      VideoRobot používá pro náhledy.</li>
  <li><b>Originální</b> — poslední, nejvyšší možnost v roletce velikosti
      — uloží snímek v rozlišení videa beze změny (po zohlednění
      zvoleného otočení).</li>
  <li><b>Kvalita JPEG</b> — míra komprese výstupu. Doporučeno <b>75</b> —
      stejná výchozí hodnota, jakou appka BTM VideoRobot používá; vyšší
      číslo znamená lepší kvalitu za cenu většího souboru.</li>
  <li><b>Přepsat / Přejmenovat</b> — co appka udělá, pokud soubor se
      stejným názvem v cílové složce už existuje. Přejmenovat je
      bezpečnější (nikdy nezahodí cizí soubor), Přepsat je rychlejší,
      pokud víte, že to nevadí.</li>
</ul>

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
