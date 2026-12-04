#include "AppHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

AppHelpDialog::AppHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — BTM Videotoolbox");
    resize(720, 640);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>BTM Videotoolbox</h1>
<p><i>verze %1</i></p>

<h2>Co appka je</h2>
<p>BTM Videotoolbox je portál jednotlivých nástrojů pro práci s videem —
každá dlaždice na hlavní stránce představuje jeden samostatný nástroj.
Zeleně/barevně zvýrazněné dlaždice jsou <b>dostupné</b>, ztlumené dlaždice
jsou <b>připravované</b> a zatím nejdou otevřít.</p>

<h2>Ovládání</h2>
<ul>
  <li>Kliknutím na dlaždici otevřete příslušný nástroj.</li>
  <li>Každá dlaždice má v levém horním rohu písmeno — stiskem odpovídající
      klávesy (A, B, C…) ji otevřete i bez myši.</li>
  <li>Uvnitř nástroje se tlačítkem <b>Zpět</b> vrátíte na tuhle hlavní
      stránku.</li>
  <li>V horním pruhu appky se u nástrojů, které vytvářejí soubory, zobrazí
      zaškrtávátko <b>Otevřít složku po vytvoření</b> — když appka dokončí
      soubor, rovnou otevře Finder/Průzkumník s tím souborem označeným;
      zrušením zaškrtnutí se to dá vypnout. Platí to napříč všemi nástroji
      najednou (jedno společné nastavení, ne zvlášť pro každý nástroj)
      a appka si ho pamatuje i po restartu. Tlačítko <b>Otevřít cílovou
      složku</b> vedle něj otevře cílovou složku aktuálního nástroje
      kdykoli, i bez čekání na dokončení. Na hlavní stránce a u nástrojů
      bez výstupu (Prozkoumat video, Porovnání videí…) se obojí vůbec
      nezobrazuje.</li>
</ul>

<h2>Dostupné nástroje</h2>
<p>Písmeno odpovídá klávesové zkratce z předchozí sekce.</p>
<ul>
  <li><b>A</b> — 🔎 <b>Prozkoumat video</b>: načte jeden videosoubor a
      zobrazí jeho technické informace (rozlišení, kodek, GOP,
      profil/level…) — rychlá kontrola, jestli je vhodný pro nasazení
      v CMS/na mediaplayerech.</li>
  <li><b>B</b> — 🔍 <b>Porovnání videí</b>: porovná dva videosoubory a
      zjistí, jestli jsou obsahově shodné, i když se liší kodekem nebo
      kompresí.</li>
  <li><b>C</b> — 🖼️ <b>Obrázek na video</b>: vyrobí MP4 video zadané
      délky ze statického obrázku.</li>
  <li><b>D</b> — 🎬 <b>Převod videa do H264/H265</b>: překóduje video do
      jiného kodeku, rozlišení, snímkové frekvence nebo otočení, s
      volbou zachovat nebo odstranit zvuk.</li>
  <li><b>E</b> — 🔗 <b>Spojování videí</b>: spojí 2 a víc videosouborů
      v zadaném pořadí do jednoho souvislého výstupu.</li>
  <li><b>F</b> — 🧩 <b>Videowall 2×2</b>: složí až 4 FullHD videa (volné
      pozice zůstanou černé) do jednoho 4K výstupu pro videostěny.</li>
  <li><b>G</b> — ✂️ <b>Zkrácení a prodloužení videa</b>: upraví délku
      videa na zvolenou cílovou délku (5 s až 1 min) — delší video zkrátí
      (ořízne konec, nebo zrychlí), kratší prodlouží (rovnoměrně
      zpomalí).</li>
  <li><b>H</b> — 🎞️ <b>Video na GIF</b>: převede videosoubory na animované
      GIFy (jde načíst víc videí najednou, každé vyprodukuje svůj vlastní
      GIF) se stejným výchozím nastavením jako nástroj BTM VideoRobot.</li>
  <li><b>I</b> — 🖼️ <b>Zmenšení obrázků</b>: hromadně zmenší obrázky (jde
      načíst víc najednou, každý vyprodukuje svůj vlastní JPEG) na
      výchozí velikost 351×200 px, stejně jako nástroj BTM VideoRobot.</li>
</ul>
<p>Zbylé dlaždice (J a dál) jsou zatím jen <b>připravované</b> — nejdou
otevřít, dokud na nich nebude práce dokončená.</p>

<h2>Nápověda k jednotlivým nástrojům</h2>
<p>Tahle nápověda popisuje appku jako celek. Konkrétní nástroje (např.
Porovnání videí) mají vlastní tlačítko <b>Nápověda</b> přímo uvnitř své
stránky, které vysvětluje, co daný nástroj přesně dělá.</p>

<hr>
<p style="color:#666;">BTM Videotoolbox vytvořil Jiří Krejčí s pomocí AI Claude.</p>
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
