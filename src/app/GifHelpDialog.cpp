#include "GifHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

GifHelpDialog::GifHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Video na GIF");
    resize(760, 780);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Video na GIF</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Video na GIF" převede videosoubory na animované GIFy — se
stejnými technickými parametry, jaké používá nástroj <i>BTM VideoRobot</i>
(fps a šířka, beze zrychlení ani zpomalení, žádná optimalizace palety
navíc). Na rozdíl od "Spojování videí" se videa <b>nespojují</b> — každé
načtené video vyprodukuje svůj vlastní GIF.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Tlačítkem <b>Přidat videa</b> (multi-select, jde vybrat víc souborů
      najednou) nebo přetažením myší (i víc souborů najednou) do plochy
      náhledu vložte videa k převodu.</li>
  <li>V seznamu <b>Videa k převodu na GIF</b> vidíte náhled, rozlišení a
      délku každého přidaného videa — kliknutím na položku se video
      přehraje v náhledu, tlačítkem <b>Odebrat vybrané</b> ho ze seznamu
      odstraníte.</li>
  <li>Nastavte otočení, fps, šířku, kam a pod jakým existujícím-souborovým
      postupem se mají GIFy uložit — název výstupu je vždy jméno zdroje
      s příponou <code>.gif</code>.</li>
  <li>Tlačítkem <b>Vytvořit GIFy</b> spustíte převod všech právě
      načtených videí rovnou, nebo je v ostrůvku <b>Fronta úkolů</b>
      tlačítkem <b>Přidat</b> jen zařadíte (každé video jako samostatný
      úkol) a rovnou začnete načítat další videa — <b>Zobrazit</b>
      kdykoliv otevře přehled fronty, <b>Zpracovat</b> ji spustí.</li>
  <li>Průběh jde kdykoliv <b>pozastavit</b> nebo <b>zrušit</b> — zrušení
      u fronty přeruší i všechny zbývající čekající úkoly, ne jen ten
      aktuální.</li>
</ol>

<h2>Slovníček — co které nastavení znamená a jaká je doporučená hodnota</h2>
<ul>
  <li><b>Otočení GIFu</b> — otočí obraz o 90°/180°, pokud video přišlo
      v jiné orientaci, než má mít výsledný GIF. Doporučeno <b>Bez
      otočení</b> (výchozí), pokud zdroj už má správnou orientaci.</li>
  <li><b>Snímková frekvence GIFu (fps)</b> — kolik snímků za sekundu bude
      mít výsledná animace (celá délka zdroje se převzorkuje na tenhle
      fps, žádné oříznutí). Doporučeno <b>10 fps</b> — stejná hodnota jako
      BTM VideoRobot, dobrý poměr plynulosti a velikosti souboru.</li>
  <li><b>Velikost GIFu</b> — u předvoleb (200, 300, 480, 640 px) cílová
      šířka, výška se dopočítá se zachováním poměru stran; výchozí
      <b>300 px</b> odpovídá nástroji VideoRobot. Volba <b>Vlastní
      zadání</b> otevře dialog, kde zadáte <b>šířku a výšku</b> v pixelech;
      zadaná hodnota se zapíše do názvu volby („Vlastní zadání: šířka × výška
      px“) a pamatuje se. Zadané rozměry jsou rámeček — GIF se do něj vejde se
      zachováním poměru stran, takže jeden rozměr může být menší než zadaný.
      Otevření dialogu a výběr téže volby znovu hodnotu změní.</li>
  <li><b>Postup v případě existujícího názvu souboru</b> — <b>Přepsat</b>
      nahradí existující soubor stejného jména, <b>Přejmenovat</b>
      automaticky předsadí "NEW_" před název, dokud není unikátní.</li>
  <li><b>Kam se uloží GIFy</b> — cílová složka (Downloads na počítači,
      nebo sdílená síťová složka). Tlačítkem <b>⚙ Spravovat umístění…</b>
      lze přidat i vlastní složky a později je zase odebrat.</li>
</ul>

<h3>Bez zvuku</h3>
<p>GIF formát zvukovou stopu vůbec nepodporuje, výstup je proto vždy
tichý.</p>

<h3>Fronta úkolů — víc videí najednou</h3>
<p>Ostrůvek <b>Fronta úkolů</b> má tři tlačítka: <b>Přidat</b> zařadí
každé právě načtené video jako samostatný úkol a vyprázdní seznam — hned
tak jde začít načítat další videa. <b>Zobrazit</b> otevře okno s
přehledem fronty — tlačítkem <b>Odebrat vybrané</b> odstraníte jednu
položku, <b>Odstranit celou frontu</b> smaže všechny najednou; okno jde
zavřít i klávesou <b>Esc</b>. <b>Zpracovat</b> spustí všechny čekající
úkoly postupně na pozadí; zrušení uprostřed fronty zastaví i zbylé
nezpracované položky, ne jen tu právě běžící.</p>

<h3>Po dokončení</h3>
<p>Úspěšně vytvořený GIF appka ověří (počet snímků, rozměry,
neporušenost), zaznamená do historie souborů a otevře na něm
Finder/Průzkumník (pokud je to zapnuté v horním pruhu appky — viz Nápověda
BTM Videotoolbox). Při chybě (i při ověření) appka torzo/poškozený výstup
sama smaže, ať v cílové složce nezůstane nedokončený soubor.</p>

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
