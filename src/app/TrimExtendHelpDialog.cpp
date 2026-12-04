#include "TrimExtendHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

TrimExtendHelpDialog::TrimExtendHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Zkrácení a prodloužení videa");
    resize(760, 780);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Zkrácení a prodloužení videa</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Zkrácení a prodloužení videa" upraví délku videa na zvolenou
cílovou délku (5 s, 10 s, 20 s, 30 s nebo 1 min) — podle toho, jak
dlouhý je zdroj vůči téhle cílové délce:</p>
<ul>
  <li><b>Video delší</b> než cílová délka se <b>zkrátí</b> — buď
      <b>useknutím konce</b> (prvních N sekund zůstane beze změny
      rychlosti, zbytek se ořízne), nebo <b>zrychlením</b> (celé video se
      rovnoměrně zrychlí, aby se vešlo do cílové délky) — podle zvolené
      roletky "Způsob zkrácení".</li>
  <li><b>Video kratší</b> než cílová délka se <b>prodlouží</b> — appka
      rovnoměrně zpomalí celé video (od začátku do konce), aby přesně
      vyplnilo cílovou délku. Tohle chování roletka "Způsob zkrácení"
      neovlivňuje, uplatní se jen u zkracování.</li>
</ul>
<p>Hodí se na sjednocení délky klipů pro signage smyčky, kde se očekává
pevná délka spotu.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Vložte jedno nebo víc videí najednou tlačítkem <b>Vložit videa</b>
      (dialog pro výběr souborů umí označit víc souborů zároveň), nebo
      je <b>přetáhněte myší</b> do plochy náhledu — funguje i pro víc
      souborů najednou. Vložená videa se zobrazí v seznamu pod náhledem.
      Tlačítky <b>Přehrát/Zastavit</b> a posuvníkem <b>Pozice</b> si
      aktuálně zobrazené video můžete rovnou přehrát.</li>
  <li><b>Klik na kterékoli video v seznamu</b> ho zobrazí v náhledu,
      appka hned ukáže, co se s ním stane (zkrácení a jak, nebo o
      kolikrát bude zpomaleno), a zpřístupní <b>jeho vlastní
      nastavení</b> v roletkách níž (cílová délka, způsob zkrácení, fps,
      kodek, datový tok, cílová složka i název výstupního souboru) —
      každé vložené video si tak může nést jinou cílovou délku a
      nastavení než ostatní. Nepotřebné video odeberete tlačítkem
      <b>Odebrat vybrané</b>.</li>
  <li>Tlačítkem <b>Úprava délky</b> spustíte zpracování <b>všech
      aktuálně vložených videí najednou</b>, každé s jeho vlastním
      nastavením, nebo je v ostrůvku <b>Fronta úkolů</b> tlačítkem
      <b>Přidat</b> hromadně zařadíte a pokračujete další skupinou
      videí — <b>Zobrazit</b> kdykoliv otevře přehled fronty,
      <b>Zpracovat</b> ji spustí.</li>
  <li>Průběh jde kdykoliv <b>pozastavit</b> nebo <b>zrušit</b> — zrušení
      u fronty přeruší i všechny zbývající čekající úkoly, ne jen ten
      aktuální.</li>
</ol>

<h3>Zvuk</h3>
<p>Obraz je vždy <b>bez slyšitelného zvuku</b> — u prodloužení appka
video zpomaluje, ale zvuk beze změny rychlosti by okamžitě ztratil
synchronizaci s obrazem (a appka nemá filtr na změnu tempa/výšky tónu
zvuku, který by to opravil). Stejná konvence platí i pro zkrácení, ať
se nástroj v obou směrech chová stejně.</p>

<h2>Slovníček — co které nastavení znamená a jaká je doporučená hodnota</h2>
<ul>
  <li><b>Cílová délka videa</b> — na jakou přesnou délku appka výstup
      upraví (5 s, 10 s, 20 s, 30 s nebo 1 min). Doporučeno
      <b>10 sekund</b> (výchozí) — typická délka spotu pro signage
      smyčky.</li>
  <li><b>Způsob zkrácení (u videa delšího než cílová délka)</b> —
      <b>Useknout konec videa</b> (výchozí) prostě ořízne video na
      cílovou délku, zbytek zahodí — rychlost pohybu v obraze zůstane
      beze změny, ale příjde o poslední část obsahu.
      <b>Zrychlit nebo zpomalit video</b> naopak zachová celý obsah a
      rovnoměrně změní jeho rychlost, aby se vešel přesně do cílové
      délky — hodí se, když je důležitější vidět celé video než
      zachovat původní rychlost. U videa kratšího než cílová délka appka
      video vždy zpomalí, bez ohledu na tuhle volbu — ta se uplatní jen
      při zkracování.</li>
  <li><b>Změna snímkové frekvence (fps)</b> — kolik snímků za sekundu
      bude mít výstup. Doporučeno <b>30 fps</b> (výchozí). Zvolte
      <b>Originální</b>, pokud chcete zachovat přesně snímkovou
      frekvenci zdroje.</li>
  <li><b>Datový tok videa</b> — kolik dat za sekundu smí výstup zabírat
      (strop, ne pevný průměr). Doporučeno <b>6 Mbit/s</b> — nad touhle
      hranicí mívají slabší přehrávače problém udržet plynulé
      přehrávání.</li>
  <li><b>Kodek pro video</b> — způsob komprese obrazu. Doporučeno
      <b>H.264</b> — nejširší kompatibilita se staršími/levnými
      zařízeními. H.265/HEVC dá menší soubor při stejné kvalitě, ale ne
      všechny starší přehrávače ho zvládnou.</li>
  <li><b>Postup v případě existujícího názvu videosouboru</b> —
      <b>Přepsat</b> nahradí existující soubor stejného jména,
      <b>Přejmenovat</b> automaticky předsadí "NEW_" před název, dokud
      není unikátní. V obou případech appka navíc hlídá, aby výstup
      nikdy nepřepsal <b>zdrojové video</b> — takovou kombinaci názvu a
      cílové složky appka rovnou zablokuje.</li>
  <li><b>Kam se uloží videosoubor</b> — cílová složka (Downloads na
      počítači, nebo sdílená síťová složka). Tlačítkem <b>⚙ Spravovat
      umístění…</b> lze přidat i vlastní složky a později je zase
      odebrat.</li>
</ul>

<h3>Fronta úkolů — víc videí najednou</h3>
<p>Ostrůvek <b>Fronta úkolů</b> má tři tlačítka: <b>Přidat</b> zařadí
<b>všechna aktuálně vložená videa</b> do fronty najednou, každé s jeho
vlastním nastavením, a vyprázdní seznam — hned tak jde vložit další
skupina videí. <b>Zobrazit</b> otevře okno s přehledem fronty —
tlačítkem <b>Odebrat vybrané</b> odstraníte jednu položku, <b>Odstranit
celou frontu</b> smaže všechny najednou; okno jde zavřít i klávesou
<b>Esc</b>. <b>Zpracovat</b> spustí všechny čekající úkoly postupně na
pozadí; zrušení uprostřed fronty zastaví i zbylé nezpracované položky, ne jen
tu právě běžící.</p>

<h3>Po dokončení</h3>
<p>Úspěšně vytvořený soubor appka ověří (kontrola kodeku, přesné cílové délky a
neporušenosti), zaznamená do historie souborů a otevře na něm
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
