#include "VideowallHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

VideowallHelpDialog::VideowallHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Videowall 2×2");
    resize(760, 780);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Videowall 2×2</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Videowall 2×2" vloží 1 až 4 videa do čtyř pozic mřížky (levá
horní, pravá horní, levá dolní, pravá dolní) a bez jakéhokoli
přeškálování je složí do jednoho 4K (3840×2160) videa — každé vložené
video zabírá přesně jednu čtvrtinu obrazu, protože 4K je přesně
2×2 násobek FullHD. Neobsazená pozice zůstává ve výstupu černá. Hodí se
na sestavení obsahu pro velkoplošné obrazovky/videostěny složené ze
4 dlaždic.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Do každé ze 4 pozic vložte video kliknutím na prázdnou plochu,
      tlačítkem <b>📁 Vložit</b> pod náhledem, nebo ho na danou pozici
      <b>přetáhněte myší</b> — všechny tři způsoby otevřou dialog výběru
      souboru <b>jen pro tu konkrétní pozici</b>. Obsazenou pozici jde
      zase vyprázdnit tlačítkem <b>✕ Odebrat</b> na stejném místě. Vyplnit
      nemusíte všechny čtyři — prázdné pozice budou ve výsledném videu
      černé.</li>
  <li><b>Každé vložené video musí mít přesně rozlišení 1920×1080
      (FullHD)</b> — appka ho jinak nesjednocuje ani neškáluje. Jiné
      rozlišení appka odmítne a video nepřidá.</li>
  <li>Tlačítky <b>Přehrát vše/Zastavit vše</b> si můžete hrubě
      zkontrolovat, co je v jednotlivých pozicích vložené (přehraje/
      zastaví všechny obsazené pozice najednou).</li>
  <li>Nastavte kodek a datový tok, pak tlačítkem <b>Sestavit videowall</b>
      spusťte zpracování rovnou, nebo ho v ostrůvku <b>Fronta úkolů</b>
      tlačítkem <b>Přidat</b> jen zařaďte a pokračujte další sestavou —
      <b>Zobrazit</b> kdykoliv otevře přehled fronty (tlačítko <b>Odebrat
      vybrané</b> na jednu položku, <b>Odstranit celou frontu</b> na
      všechny najednou; jde zavřít i klávesou <b>Esc</b>),
      <b>Zpracovat</b> frontu spustí. Po zařazení do fronty (i po
      spuštění) se všechny 4 pozice vyprázdní, ať je stránka připravená
      na další sestavu.</li>
  <li>Průběh jde kdykoliv <b>pozastavit</b> nebo <b>zrušit</b> — zrušení
      u fronty přeruší i všechny zbývající čekající úkoly, ne jen ten
      aktuální.</li>
</ol>

<h2>Slovníček — co které nastavení znamená a jaká je doporučená hodnota</h2>
<ul>
  <li><b>Kodek pro video</b> — způsob komprese obrazu. Doporučeno
      <b>H.264</b> — nejširší kompatibilita se staršími/levnými
      zařízeními. H.265/HEVC dá menší soubor při stejné kvalitě, ale ne
      všechny starší přehrávače ho zvládnou.</li>
  <li><b>Datový tok videa</b> — kolik dat za sekundu smí výstup zabírat
      (strop, ne pevný průměr). Doporučeno <b>10 Mbit/s</b> — 4K obraz
      složený ze 4 nezávislých videí potřebuje víc datového toku než
      běžné FullHD; minimum <b>6 Mbit/s</b> volte jen u jednoduššího obsahu.</li>
  <li><b>Postup v případě existujícího názvu videosouboru</b> —
      <b>Přepsat</b> nahradí existující soubor stejného jména,
      <b>Přejmenovat</b> automaticky předsadí "NEW_" před název, dokud
      není unikátní. Appka navíc hlídá, aby výstup nikdy nepřepsal žádné
      z vložených zdrojových videí — takovou kombinaci názvu a cílové
      složky rovnou zablokuje.</li>
  <li><b>Kam se uloží videosoubor</b> — cílová složka (Downloads na
      počítači, nebo sdílená síťová složka). Tlačítkem <b>⚙ Spravovat
      umístění…</b> lze přidat i vlastní složky a později je zase
      odebrat.</li>
</ul>

<h3>Zvuk</h3>
<p>Obraz je vždy bez slyšitelného zvuku — u 4 souběžně běžících videí by
nebylo jasné, které z nich by se mělo použít, a signage videowally
typicky běží potichu. Výstup neobsahuje žádnou zvukovou stopu.</p>

<h3>Různá délka vložených videí</h3>
<p>Pokud mají obsazené pozice různou délku, appka se při spuštění zeptá,
jestli chcete výstup <b>zkrátit na délku nejkratšího</b> vloženého videa
(delší pozice se prostě přestanou "hrát" ve stejný okamžik jako ta
nejkratší), nebo akci <b>zrušit</b> a některé video nahradit.</p>

<h3>Výchozí název výstupního souboru</h3>
<p>Appka navrhne název automaticky — vezme prvních 5 znaků z názvu
KAŽDÉ obsazené pozice (v pořadí levá horní, pravá horní, levá dolní,
pravá dolní) a spojí je za sebou bez oddělovače. Název jde kdykoliv
ručně přepsat.</p>

<h3>Po dokončení</h3>
<p>Úspěšně vytvořený soubor appka ověří (kontrola kodeku, rozlišení,
délky a neporušenosti), zaznamená do historie souborů a otevře na něm
Finder/Průzkumník (pokud je to zapnuté v horním pruhu appky — viz Nápověda
BTM Videotoolbox). Při chybě (i při ověření) appka torzo/poškozený
výstup sama smaže, ať v cílové složce nezůstane nedokončený soubor.</p>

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
