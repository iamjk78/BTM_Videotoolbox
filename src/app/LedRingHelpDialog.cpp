#include "LedRingHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

LedRingHelpDialog::LedRingHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — LED prstenec");
    resize(760, 780);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>LED prstenec</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Kruhová LED obrazovka je ve skutečnosti pás rozdělený na <b>čtyři
segmenty 720×240 px</b>, které se po obvodu skládají za sebe. Přehrávač
ale umí jen běžné FullHD video, takže se ty čtyři segmenty do FullHD
snímku "zabalí" jako mřížka 2×2 v jeho levé horní části:</p>
<pre>
  segment 1 (0,0)      segment 2 (720,0)
  segment 3 (0,240)    segment 4 (720,240)
</pre>
<p>Karta umí dvě věci a rozlišuje je roletkou <b>Zkontrolovat grafiku /
Upravit grafiku</b>:</p>
<ul>
  <li><b>Zkontrolovat grafiku</b> (výchozí) — čistá kontrola zdroje.
      Nic se nepřeskládává, jen se vygenerují náhledy v přirozeném pořadí
      segmentů (1, 2, 3, 4), ať je vidět, jak zdroj skutečně vypadá.
      <b>Finální video se v tomhle režimu nevytváří</b> — bez přeskládání
      by na LED prstenci nedávalo smysl.</li>
  <li><b>Upravit grafiku</b> — segmenty se <b>přeskládají</b> do pořadí,
      ve kterém je čte fyzický LED prstenec, a lze vyrobit i skutečné
      finální video pro přehrávač.</li>
</ul>
<p>Ke každému výstupu jde ještě před nasazením ověřit, že obsah sedí —
hlavně že na sebe navazuje <b>spoj</b>, tedy místo, kde se konec pásu
potkává s jeho začátkem; ten je stejný bez ohledu na zvolený režim.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Vložte jedno nebo víc videí tlačítkem <b>🎬 Vložit videa</b>,
      kliknutím do náhledu, nebo je <b>přetáhněte myší</b>. Zdroj musí mít
      přesně <b>1920×1080</b> — video s jiným rozlišením karta odmítne
      rovnou při vkládání, ne až při zpracování.</li>
  <li>Vložená videa se objeví v seznamu pod náhledem; klik na položku ji
      přehraje, tlačítkem <b>🗑 Odebrat vybrané</b> ji zase odstraníte.</li>
  <li>Zvolte režim <b>Zkontrolovat grafiku / Upravit grafiku</b> a
      zaškrtněte, které ze čtyř výstupů chcete vyrobit — nemusíte pokaždé
      generovat všechny.</li>
  <li>Nastavte <b>kodek</b>, <b>datový tok</b>, <b>cílovou složku</b>,
      volitelně <b>název souboru</b> a co dělat, pokud soubor stejného
      jména už existuje.</li>
  <li>Tlačítko <b>⭕ Vytvořit pro LED prstenec</b> zpracuje všechna
      vložená videa najednou — z každého vzniknou vybrané výstupy.</li>
</ol>

<h2>Co karta vytvoří</h2>
<p>Popisek pod checkboxy vždy ukazuje aktuální výběr a celkový počet
souborů. Názvy vycházejí ze jména zdrojového videa (nebo ze společného
pole <b>Název souboru</b>, je-li vyplněné); <b>finální video si drží
holý název</b>, náhledy mají rozlišovací příponu.</p>
<ul>
  <li><b>&lt;název&gt;.mp4</b> — 1920×1080, <b>tohle se nahrává do
      přehrávače</b> (jen v režimu Upravit grafiku). Segmenty jsou
      přeskládané o jednu pozici (2, 3, 4, 1) na černém plátně, zbytek
      snímku zůstává černý.</li>
  <li><b>&lt;název&gt;_nahled_prstenec.mp4</b> — 1920×160. Celý rozvinutý
      prstenec v jednom pruhu — v Upravit grafiku segmenty 2, 3, 4, 1
      vedle sebe, ve Zkontrolovat grafiku přirozené pořadí 1, 2, 3, 4.</li>
  <li><b>&lt;název&gt;_nahled_spoj.mp4</b> — 1440×240, bez zmenšení.
      Konec pásu (segment 4) vlevo a jeho začátek (segment 1) vpravo —
      nejdetailnější pohled na to, jestli spoj navazuje, nebo je v něm
      vidět zlom. Stejné v obou režimech.</li>
  <li><b>&lt;název&gt;_nahled_spoj_smycka.mp4</b> — 1920×106. Obsah
      poskládaný dokola (4, 1, 2, 3, 4, 1) se <b>žlutými svislými
      čárami</b> přesně v místech, kde se prstenec uzavírá — ukáže spoj
      v kontextu okolního obrazu, ne jen samotný šev. Stejné v obou
      režimech.</li>
</ul>

<h2>Slovníček — co které nastavení znamená</h2>
<ul>
  <li><b>Zkontrolovat grafiku / Upravit grafiku</b> — viz vysvětlení
      výše. Přepnutí zpátky do Upravit grafiku obnoví zaškrtnutí Finálního
      videa přesně tak, jak bylo předtím.</li>
  <li><b>Vyrobit: Finální video / Náhled prstence / Náhled spoje / Náhled
      spoje ve smyčce</b> — čtyři nezávislé checkboxy, výběr platí pro
      celou dávku vložených videí najednou. Finální video jde zaškrtnout
      jen v režimu Upravit grafiku — ve Zkontrolovat grafiku je zašedlé.</li>
  <li><b>Název souboru</b> — nepovinné, platí pro všechna vložená videa
      najednou. Prázdné pole = každé video si drží svůj vlastní název
      (podle zdroje); vyplníte-li ho, použije se stejný základ pro
      všechna vložená videa (kolizi mezi nimi appka vyřeší podle volby
      Přepsat/Přejmenovat).</li>
  <li><b>Kodek pro video</b> — <b>H264</b> (výchozí) přehraje prakticky
      cokoli. <b>H265</b> dá při stejné kvalitě menší soubor, ale starší
      přehrávače ho nemusí zvládnout — u signage se vyplatí ověřit na
      konkrétním zařízení.</li>
  <li><b>Datový tok videa</b> — strop pro množství dat za sekundu.
      Doporučeno <b>6 Mbit/s</b> (výchozí); appka enkóduje na konstantní
      <i>kvalitu</i>, takže výsledný soubor bývá menší a tenhle údaj se
      uplatní jen u nejnáročnějších scén.</li>
  <li><b>Kam se uloží videosoubory</b> — cílová složka. Tlačítkem
      <b>⚙ Spravovat umístění…</b> lze přidat i vlastní složky a později
      je zase odebrat.</li>
  <li><b>Postup v případě existujícího názvu videosouboru</b> —
      <b>Přejmenovat</b> (výchozí) předsadí "NEW_" před název, dokud není
      volný; <b>Přepsat</b> existující soubor nahradí.</li>
</ul>

<h2>Na co si dát pozor</h2>
<ul>
  <li>Skládání je <b>čistý ořez a přesun pixelů</b> — u finálního videa
      ani u náhledu spoje se nic nepřeškaluje, takže obsah neztrácí
      ostrost. Zmenšují se jen dva široké náhledy, kde by jinak výsledek
      byl nepoužitelně dlouhý pruh.</li>
  <li><b>Slyšitelný zvuk se nezapisuje</b> do žádného z výstupů — LED
      prstenec ho nepřehrává.</li>
  <li>Snímková frekvence se přebírá ze zdroje beze změny.</li>
</ul>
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
