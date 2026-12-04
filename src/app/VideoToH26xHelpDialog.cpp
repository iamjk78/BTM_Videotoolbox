#include "VideoToH26xHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

VideoToH26xHelpDialog::VideoToH26xHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Převod videa do H264/H265");
    resize(760, 780);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Převod videa do H264/H265</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Převod videa do H264/H265" načte existující videosoubor a
vytvoří jeho novou kopii v jiném kodeku, rozlišení, snímkové frekvenci
nebo otočení — s volbou, jestli má zůstat zvuková stopa. Hodí se hlavně
na sjednocení videí z různých zdrojů (telefony, kamery, stažené soubory)
na jednotný formát vhodný pro nasazení v CMS/na mediaplayerech (digital
signage, levné Android boxy, Raspberry Pi apod.).</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Vložte jedno nebo víc videí najednou tlačítkem <b>Vložit videa</b>
      (dialog pro výběr souborů umí označit víc souborů zároveň), nebo
      je <b>přetáhněte myší</b> do plochy náhledu — funguje i pro víc
      souborů najednou. Vložená videa se zobrazí v seznamu pod náhledem.
      Tlačítky <b>Přehrát/Zastavit</b> si aktuálně zobrazené video
      můžete rovnou přehrát.</li>
  <li><b>Klik na kterékoli video v seznamu</b> ho zobrazí v náhledu a
      zpřístupní <b>jeho vlastní nastavení</b> v roletkách níž (rozlišení,
      fps, otočení, datový tok, zvuk, kodek, cílová složka i název
      výstupního souboru) — každé vložené video si tak může nést úplně
      jiné nastavení než ostatní. Nepotřebné video odeberete tlačítkem
      <b>Odebrat vybrané</b>.</li>
  <li>V údajích o videu vedle náhledu <b>bliká</b> (střídá černou a
      červenou) délka, pokud není přesně 10 s, a zvlášť počet snímků, pokud
      není 300 — upozornění, že video neodpovídá standardu spotu.</li>
  <li>Tlačítkem <b>Převést video</b> spustíte kódování <b>všech aktuálně
      vložených videí najednou</b>, každé s jeho vlastním nastavením,
      nebo je v ostrůvku <b>Fronta úkolů</b> tlačítkem <b>Přidat</b>
      hromadně zařadíte a pokračujete další skupinou videí —
      <b>Zobrazit</b> kdykoliv otevře přehled fronty, <b>Zpracovat</b>
      ji spustí.</li>
  <li>Průběh jde kdykoliv <b>pozastavit</b> nebo <b>zrušit</b> — zrušení
      u fronty přeruší i všechny zbývající čekající úkoly, ne jen ten
      aktuální.</li>
</ol>

<h2>Slovníček — co které nastavení znamená a jaká je doporučená hodnota</h2>
<ul>
  <li><b>Otočení výstupního videa</b> — otočí obraz o zadaný úhel (bez
      ohledu na to, jestli zdroj nese metadata o pootočení). Náhled ve
      přehrávači se otočí spolu s výběrem, takže je hned vidět, jak bude
      výsledek vypadat. Doporučeno <b>bez otočení</b>, pokud video už
      vypadá správně.</li>
  <li><b>Změna rozlišení</b> — cílový rámeček obrazu (<b>FullHD</b>,
      <b>4K</b>, <b>1280×1024</b> nebo <b>1920×870</b>); video se do něj
      vejde se zachováním poměru stran, appka ho nikdy neroztáhne mimo
      rámeček ani neořízne. U videa <b>na výšku</b> (po otočení) appka
      rámeček automaticky prohodí, ať se využije naplno. Roletka rovnou
      ukazuje <b>skutečný</b> výsledný rozměr pro aktuální zdroj a jeho
      otočení — u jiného poměru stran, než má rámeček, bude výsledek
      menší než jeho nominální rozměr. Doporučeno <b>Originální</b>
      (beze změny), pokud zdroj už odpovídá požadavku; jinak
      <b>FullHD</b> — nejširší kompatibilita se slabšími přehrávači.
      Zvětšení nad rámec zdrojového rozlišení appka před spuštěním
      upozorní (obraz by byl rozmazaný).</li>
  <li><b>Změna délky videa</b> — upraví výstup na přesných <b>10 sekund</b>
      (standardní délka spotu). <b>Originální</b> (výchozí) nechá délku
      beze změny a v roletce je vidět skutečná délka zdroje.
      <b>Zkrátit na 10 sekund useknutím konce</b> zahodí všechny snímky za
      10. sekundou; <b>Zkrátit na 10 sekund zrychlením</b> celé video
      zrychlí, aby trvalo právě 10 s; <b>Prodloužit na 10 sekund
      zpomalením</b> ho zpomalí na 10 s. Volby jsou dostupné jen tam, kde
      dávají smysl: zkrácení jen u zdroje <b>delšího</b> než 10 s,
      prodloužení jen u <b>kratšího</b>; u zdroje přesně na 10 s je nabídka
      šedá. Při jakékoli změně délky se zvuk nepřenáší (nešlo by ho udržet
      v souladu s obrazem), proto je volba <b>Ponechat originální</b> pak
      nedostupná. Pozor: zrychlení i zpomalení obraz převzorkuje bez
      interpolace, takže u velkých změn rychlosti může pohyb vypadat méně
      plynule.</li>
  <li><b>Změna snímkové frekvence (fps)</b> — kolik snímků za sekundu
      bude mít výstup. Doporučeno <b>30 fps</b> (výchozí) — sjednocení na
      stejnou hodnotu se hodí při míchání videí z různých zdrojů do jedné
      smyčky/playlistu. Zvolte <b>Originální</b>, pokud chcete zachovat
      přesně snímkovou frekvenci zdroje.</li>
  <li><b>Datový tok videa</b> — kolik dat za sekundu smí výstup zabírat
      (strop, ne pevný průměr — skutečná velikost souboru může být nižší).
      Doporučeno <b>6 Mbit/s</b> — nad touhle hranicí mívají slabší
      přehrávače problém udržet plynulé přehrávání; vyšší hodnoty (10–25
      Mbit/s) volte jen pro náročnější obsah nebo výkonnější přehrávače.</li>
  <li><b>Zvuk</b> — jestli výstup převezme zvukovou stopu zdroje beze
      změny (stream copy, žádné nové kódování zvuku), nebo bude bez zvuku.
      Doporučeno <b>Vypnout</b> — signage smyčky typicky běží potichu a
      přítomná zvuková stopa zbytečně zatěžuje přehrávač i úložiště;
      zvolte <b>Ponechat originální</b>, jen pokud výstup zvuk skutečně
      potřebuje.</li>
  <li><b>Kodek pro video</b> — způsob komprese obrazu. Doporučeno
      <b>H.264</b> — nejširší kompatibilita se staršími/levnými
      zařízeními. H.265/HEVC dá menší soubor při stejné kvalitě, ale ne
      všechny starší přehrávače ho zvládnou.</li>
  <li><b>Postup v případě existujícího názvu videosouboru</b> —
      <b>Přepsat</b> nahradí existující soubor stejného jména,
      <b>Přejmenovat</b> automaticky předsadí "NEW_" před název, dokud
      není unikátní. V obou případech appka navíc hlídá, aby výstup
      nikdy nepřepsal <b>zdrojové video</b> (vlastní/cizí soubor by tak
      mohl nenávratně zmizet) — takovou kombinaci názvu a cílové složky
      appka rovnou zablokuje.</li>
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
pozadí; zrušení uprostřed fronty zastaví i zbylé nezpracované položky,
ne jen tu právě běžící.</p>

<h3>Po dokončení</h3>
<p>Úspěšně vytvořený soubor appka ověří (kontrola kodeku, délky a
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
