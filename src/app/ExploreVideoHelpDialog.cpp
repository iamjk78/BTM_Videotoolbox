#include "ExploreVideoHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

ExploreVideoHelpDialog::ExploreVideoHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Prozkoumat video");
    resize(760, 780);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Prozkoumat video</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Prozkoumat video" načte jeden nebo víc videosouborů najednou,
přehraje vybraný a zobrazí o něm podrobné technické informace. Cílem je
rychle ověřit, jestli je soubor <b>vhodný pro nasazení v CMS/na
mediaplayerech</b> (digital signage, levné Android boxy, Raspberry Pi
apod.), nebo jestli je potřeba ho nejdřív upravit (překódovat, zmenšit,
ořezat…) — třeba i porovnáním víc souborů vedle sebe.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Vložte jedno nebo víc videí najednou tlačítkem <b>Otevřít videa</b>
      (dialog pro výběr souborů umí označit víc souborů zároveň), nebo
      je <b>přetáhněte myší</b> do plochy náhledu — funguje i pro víc
      souborů najednou. Vložená videa se zobrazí v seznamu pod náhledem.</li>
  <li>Aktuálně zobrazené video se rovnou přehraje náhledem prvního
      snímku a appka zobrazí všechny zjištěné informace — základní
      vedle náhledu, podrobnější pod posuvníkem v sekci "Doplňkové
      informace". <b>Klik na kterékoli video v seznamu</b> ho zobrazí a
      přepočítá informace pro ten konkrétní soubor — žádné nastavení se
      přitom nemění, jde jen o prohlížení. Nepotřebné video odeberete
      tlačítkem <b>Odebrat vybrané</b>.</li>
  <li>Tlačítky <b>Přehrát/Zastavit</b> a posuvníkem <b>Pozice</b> si
      aktuálně zobrazené video přehrajte nebo přeskočte na libovolné
      místo.</li>
</ol>
<p>Řádky, které appka u konkrétního souboru nedokázala zjistit (typicky
volná metadata jako autor nebo program, ve kterém video vzniklo), se
prostě nezobrazí — nejde o chybu, jen o to, že tahle informace v
souboru vůbec není uložená.</p>

<h2>Slovníček — co který údaj znamená a jaká je doporučená hodnota pro CMS</h2>

<h3>Základní informace</h3>
<ul>
  <li><b>Rozlišení</b> — šířka a výška obrazu v pixelech. Doporučeno
      <b>1920×1080 (FullHD)</b> — vyšší rozlišení zbytečně zatěžuje slabší
      přehrávače, nižší vypadá rozmazaně na velkých obrazovkách.</li>
  <li><b>Poměr stran</b> — poměr šířky a výšky obrazu. Doporučeno
      <b>16:9</b> — odpovídá naprosté většině obrazovek používaných pro
      signage.</li>
  <li><b>Délka</b> — celková délka videa v sekundách podle skutečné
      hodnoty (celé číslo, např. <b>10 s</b>, nebo včetně desetin, setin či
      tisícin, např. <b>10.04 s</b>), spolu s celkovým počtem snímků.
      Doporučeno <b>10 s a 300 snímků</b> (30 FPS) — odchylka, i
      jednomilisekundová, se hlásí poznámkou „má být 10 sekund"; jiný počet
      snímků než 300 poznámkou s rozdílem („o N víc / méně").
      Jinak záleží na konkrétním nasazení (smyčka na signage bývá krátká,
      řádově sekundy až desítky sekund).</li>
  <li><b>FPS (snímková frekvence)</b> — kolik snímků za sekundu video
      obsahuje. Doporučeno <b>30 FPS</b> — běžný standard, který zvládne
      přehrát prakticky každý přehrávač.</li>
  <li><b>Kodek</b> — způsob komprese obrazu. Doporučeno <b>H.264</b> —
      nejširší kompatibilita se staršími/levnými zařízeními. H.265/HEVC
      dá menší soubor, ale ne všechny starší přehrávače ho zvládnou.</li>
  <li><b>Bitrate (video)</b> — kolik dat za sekundu video zabírá. Doporučeno
      <b>do 6 Mbit/s</b> — nad touhle hranicí mívají slabší přehrávače
      problém udržet plynulé přehrávání.</li>
  <li><b>Audio</b> — jestli video obsahuje zvukovou stopu. Doporučeno
      <b>bez zvuku</b> — signage smyčky typicky běží potichu (obchody,
      čekárny) a přítomná zvuková stopa zbytečně zatěžuje přehrávač i
      úložiště.</li>
</ul>

<h3>Doplňkové informace</h3>
<ul>
  <li><b>Snímkování (CFR/VFR)</b> — jestli má video konstantní frekvenci
      snímků (CFR) po celou dobu, nebo proměnnou (VFR, běžné u videí z
      telefonu). Doporučeno <b>konstantní (CFR)</b> — proměnná frekvence
      umí na řadě levných přehrávačů způsobit trhané přehrávání nebo
      rozjetý zvuk/obraz.</li>
  <li><b>GOP (interval klíčových snímků)</b> — jak často se ve videu
      objevuje "klíčový" snímek, od kterého lze video začít přehrávat
      bez nutnosti dekódovat vše od začátku. Doporučeno <b>~30 snímků
      (přibližně jednou za sekundu při 30 FPS)</b> — kratší interval
      znamená spolehlivější a rychlejší seekování, hlavně na slabším
      hardwaru.</li>
  <li><b>Profil/level</b> — konkrétní varianta a "náročnost" kodeku
      (např. H.264 High profil, úroveň 4.1). Doporučeno <b>High/Main
      profil</b> s levelem odpovídajícím rozlišení (pro FullHD level
      4.1) — vyšší profil/level umí levné přehrávače rovnou odmítnout,
      i když samotný kodek (H.264) podporují.</li>
  <li><b>B-snímky (nejdelší řetězec)</b> — kolik obousměrně predikovaných
      (B) snímků jde ve videu za sebou, zjištěno rozborem samotného
      obrazového proudu (spolehlivější než údaj z hlavičky souboru).
      Doporučeno <b>2</b> — vyšší hodnoty (8+, typické u nejkvalitnějších
      enkódovacích presetů) umí dělat problémy levným/hardwarovým
      dekodérům, např. Raspberry Pi signage playerům.</li>
  <li><b>Pixel formát</b> — jak jsou barevná data uvnitř souboru uložená.
      Doporučeno <b>yuv420p</b> — nejširší podporovaný formát napříč
      hardwarovými dekodéry.</li>
  <li><b>Bitrate (celý soubor)</b> — datový tok celého souboru včetně
      zvuku a režie kontejneru, ne jen obrazu samotného. Měl by být jen
      mírně vyšší než bitrate videa — velký rozdíl značí neobvykle
      objemnou zvukovou stopu nebo metadata.</li>
  <li><b>Barevný prostor</b> — jaká barevná konvence (např. BT.709) se
      použila při uložení barev. Doporučeno <b>BT.709</b> — standard pro
      HD video; jiná/chybějící hodnota může na některých displejích vést
      k mírně posunutým barvám.</li>
  <li><b>Rotace</b> — jestli video nese metadata o pootočení (běžné u
      videí natočených na výšku telefonem). Doporučeno <b>0°</b> — appka
      podle rotace obraz sama neotáčí a ne všechny přehrávače ji
      respektují, takže je bezpečnější mít video už fyzicky natočené
      správně, ne spoléhat na tenhle příznak.</li>
  <li><b>Velikost souboru</b> — celková velikost na disku. Nemá pevné
      doporučení, ale menší soubor znamená rychlejší kopírování na
      USB/úložiště mediaplayeru a menší nároky na místo.</li>
  <li><b>Faststart (rychlý start)</b> — jestli jsou metadata (moov box)
      na začátku MP4 souboru. Doporučeno <b>ano</b> — video se pak dá
      začít přehrávat okamžitě, bez čekání na stažení/načtení celého
      souboru. Týká se jen MP4/MOV souborů.</li>
  <li><b>Počet stop</b> — kolik video a audio stop soubor obsahuje.
      Doporučeno <b>1 video (a nejvýš 1 audio)</b> — appka vždy přehraje
      jen tu "nejlepší", ale víc stop v souboru může plést některé
      přehrávače nebo zbytečně zvětšovat soubor.</li>
  <li><b>Kanály</b> — počet audio kanálů (mono/stereo/5.1…), relevantní
      jen pokud video má zvuk (viz doporučení u Audio výš — bez zvuku
      se kanály netýkají).</li>
</ul>

<h3>Metadata autora/nástroje</h3>
<p>Volitelné údaje o původu souboru (v jakém programu vznikl, kdy, kdo
je autorem apod.) — appka je zobrazí, jen pokud je soubor obsahuje.
Nejde o standardizovanou povinnost, spousta nástrojů (hlavně rychlé
exporty) je nevyplňuje vůbec. Netýkají se kompatibility s CMS, jsou
jen informativní — např. pro dohledání, proč konkrétní soubor dělá
neobvyklé problémy (třeba podle jména exportujícího programu).</p>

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
