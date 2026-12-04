#include "VideoMergeHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

VideoMergeHelpDialog::VideoMergeHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Spojování videí");
    resize(760, 780);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Spojování videí</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Spojování videí" postupně načte 2 a víc videosouborů a spojí je
v pořadí, ve kterém byla přidána, do jednoho souvislého výstupu — se
stejným nastavením kodeku, rozlišení, snímkové frekvence, otočení a
datového toku jako karta "Převod videa do H264/H265". Hodí se na
sestavení jedné smyčky/playlistu z víc kratších klipů, aniž by je bylo
potřeba spojovat externím nástrojem předem.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Tlačítkem <b>Přidat videa</b> vložte všechna videa <b>v pořadí, ve
      kterém se mají spojit</b> — dialog pro výběr souborů umí označit
      víc souborů zároveň (přidají se v pořadí, ve kterém jsou ve výběru
      seřazená), nebo je stejně tak <b>přetáhněte myší</b> do plochy
      náhledu, i víc najednou. Pořadí se řídí výhradně pořadím přidání a
      v UI ho nejde přeuspořádat. Spletete-li se, odeberte video ze
      seznamu a přidejte ho znovu ve správném pořadí.</li>
  <li><b>Všechna videa musí mít shodné rozlišení</b> — appka ho
      nesjednocuje (žádné černé pruhy ani deformace). Zkusíte-li přidat
      video jiného rozlišení, appka vás na to upozorní a video nepřidá.</li>
  <li>V seznamu <b>Videa ke spojení</b> vidíte náhled, rozlišení a délku
      každého přidaného videa — nepotřebné odeberete tlačítkem
      <b>Odebrat vybrané</b>.</li>
  <li>Nastavte požadovaný výstup (rozlišení, fps, otočení, datový tok,
      zvuk, kodek, kam a pod jakým názvem se má uložit).</li>
  <li>Tlačítkem <b>Spojit videa</b> spustíte spojení rovnou, nebo ho
      v ostrůvku <b>Fronta úkolů</b> tlačítkem <b>Přidat</b> jen
      zařadíte a rovnou začnete skládat další skupinu videí —
      <b>Zobrazit</b> kdykoliv otevře přehled fronty, <b>Zpracovat</b> ji
      spustí. Po zařazení do fronty (i po spuštění spojení) se seznam
      videí vyprázdní, ať je stránka připravená na další skupinu.</li>
  <li>Průběh jde kdykoliv <b>pozastavit</b> nebo <b>zrušit</b> — zrušení
      u fronty přeruší i všechny zbývající čekající úkoly, ne jen ten
      aktuální.</li>
</ol>

<h2>Slovníček — co které nastavení znamená a jaká je doporučená hodnota</h2>
<ul>
  <li><b>Otočení výstupního videa</b> — otočí obraz o zadaný úhel, stejně
      pro všechna spojovaná videa. Doporučeno <b>bez otočení</b>, pokud
      videa už vypadají správně.</li>
  <li><b>Změna rozlišení</b> — cílový rámeček výstupu (<b>FullHD</b>,
      <b>4K</b>, <b>1280×1024</b> nebo <b>1920×870</b>); video se do něj
      vejde se zachováním poměru stran, appka ho nikdy neroztáhne mimo
      rámeček ani neořízne. U videa <b>na výšku</b> appka rámeček
      automaticky prohodí, ať se využije naplno. Roletka rovnou ukazuje
      <b>skutečný</b> výsledný rozměr, vypočtený z rozlišení prvního
      přidaného videa (u zbylých je stejné, appka to hlídá) a
      zvoleného otočení — u jiného poměru stran, než má rámeček, bude
      výsledek menší než jeho nominální rozměr. Doporučeno
      <b>Originální</b> (beze změny).</li>
  <li><b>Změna snímkové frekvence (fps)</b> — kolik snímků za sekundu
      bude mít výstup. Doporučeno <b>30 fps</b> (výchozí) — zdrojová
      videa se smí lišit ve fps (na rozdíl od rozlišení appka nevyžaduje
      shodu), sjednocení na jednu hodnotu je proto praktické. Zvolte
      <b>Originální</b>, pokud chcete zachovat fps prvního přidaného
      videa.</li>
  <li><b>Datový tok videa</b> — kolik dat za sekundu smí výstup zabírat
      (strop, ne pevný průměr). Doporučeno <b>6 Mbit/s</b> — nad touhle
      hranicí mívají slabší přehrávače problém udržet plynulé přehrávání.</li>
  <li><b>Zvuk</b> — jestli výstup zvuk zachová, nebo bude bez zvuku.
      Doporučeno <b>Vypnout</b> — signage smyčky typicky běží potichu.</li>
  <li><b>Kodek pro video</b> — způsob komprese obrazu. Doporučeno
      <b>H.264</b> — nejširší kompatibilita se staršími/levnými
      zařízeními.</li>
  <li><b>Postup v případě existujícího názvu videosouboru</b> —
      <b>Přepsat</b> nahradí existující soubor stejného jména,
      <b>Přejmenovat</b> automaticky předsadí "NEW_" před název, dokud
      není unikátní. V obou případech appka navíc hlídá, aby výstup
      nikdy nepřepsal žádné ze <b>zdrojových videí</b> — takovou
      kombinaci názvu a cílové složky appka rovnou zablokuje.</li>
  <li><b>Kam se uloží videosoubor</b> — cílová složka (Downloads na
      počítači, nebo sdílená síťová složka). Tlačítkem <b>⚙ Spravovat
      umístění…</b> lze přidat i vlastní složky a později je zase
      odebrat.</li>
</ul>

<h3>Výchozí název výstupního souboru</h3>
<p>Appka navrhne název automaticky — vezme <b>prvních 5 znaků z názvu
každého přidaného videa</b> (bez přípony) a spojí je za sebou bez
oddělovače. Ze souborů <i>01_uvod.mp4</i> a <i>02_hlavni_cast.mp4</i> tak
vznikne <i>01_uv02_hl.mp4</i>. Název jde kdykoliv ručně přepsat.</p>

<h3>Fronta úkolů — víc skupin videí najednou</h3>
<p>Ostrůvek <b>Fronta úkolů</b> má tři tlačítka: <b>Přidat</b> přidá
aktuálně sestavenou skupinu videí do fronty a vyprázdní seznam — hned
tak jde začít skládat další skupinu. <b>Zobrazit</b> otevře okno
s přehledem fronty — tlačítkem <b>Odebrat vybrané</b> odstraníte jednu
položku, <b>Odstranit celou frontu</b> smaže všechny najednou; okno jde
zavřít i klávesou <b>Esc</b>. <b>Zpracovat</b> spustí všechny čekající
úkoly postupně na pozadí; zrušení uprostřed fronty zastaví i zbylé
nezpracované položky, ne jen tu právě běžící.</p>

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
