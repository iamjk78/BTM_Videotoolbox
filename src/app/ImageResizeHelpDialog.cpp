#include "ImageResizeHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

ImageResizeHelpDialog::ImageResizeHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Zmenšení obrázků");
    resize(760, 780);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Zmenšení obrázků</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Zmenšení obrázků" hromadně zmenší obrázky na menší velikost —
se stejným postupem, jaký používá nástroj <i>BTM VideoRobot</i>. Na
rozdíl od "Obrázek na video" tenhle nástroj obrázek needituje, jen ho
(volitelně) otočí, zmenší a uloží jako JPEG. Každé načtené vyprodukuje svůj
vlastní výstupní soubor.</p>

<h2>Jak kartu používat</h2>
<ol>
  <li>Tlačítkem <b>Přidat obrázky</b> (multi-select, jde vybrat víc
      souborů najednou) nebo přetažením myší (i víc souborů najednou) do
      plochy náhledu vložte obrázky ke zmenšení.</li>
  <li>V seznamu <b>Obrázky ke zmenšení</b> vidíte náhled a rozlišení
      každého přidaného obrázku — kliknutím na položku se zobrazí v
      náhledu, tlačítkem <b>Odebrat vybrané</b> ho ze seznamu
      odstraníte.</li>
  <li>Nastavte cílovou velikost, případné otočení, kam a pod jakým existujícím-souborovým
      postupem se mají výstupy uložit — název výstupu je vždy jméno
      zdroje s příponou <code>.jpg</code>.</li>
  <li>Tlačítkem <b>Zmenšit obrázky</b> spustíte zpracování všech právě
      načtených obrázků rovnou, nebo je v ostrůvku <b>Fronta úkolů</b>
      tlačítkem <b>Přidat</b> jen zařadíte (každý obrázek jako
      samostatný úkol) a rovnou začnete načítat další —
      <b>Zobrazit</b> kdykoliv otevře přehled fronty, <b>Zpracovat</b>
      ji spustí.</li>
</ol>

<h2>Slovníček — co které nastavení znamená a jaká je doporučená hodnota</h2>
<ul>
  <li><b>Cílová velikost obrázku</b> — box, do kterého se obrázek
      promítne. Škáluje se podle orientace zdroje (ne prosté "vejde se
      do boxu"): u obrázků na šířku se srovná šířka na cílovou hodnotu a
      výška se dopočítá, u obrázků na výšku (nebo čtvercových) naopak.
      U běžných fotek na šířku s poměrem stran blízko 4:3 tak výsledná
      výška může mírně přesáhnout cílovou hodnotu — to je záměr, stejné
      chování jako BTM VideoRobot. Doporučeno <b>351×200 px</b> — stejná
      hodnota jako Videorobot. Volba <b>Vlastní zadání</b> otevře dialog,
      kde zadáte <b>šířku a výšku</b> v pixelech; zadaná hodnota se zapíše
      do názvu volby („Vlastní zadání: šířka × výška px“), pamatuje se a
      platí jako rámeček se stejným pravidlem jako přednastavené velikosti.
      Při <b>Platnosti</b> „pouze pro aktuální“ se vlastní velikost uloží
      jen aktuálnímu obrázku.</li>
  <li><b>Otočení obrázku</b> — <b>Bez otočení</b> (výchozí),
      <b>Doleva</b> (o 90° proti směru hodinových ručiček), <b>Doprava</b>
      (o 90° po směru) nebo <b>O 180 stupňů</b>. Obrázek se otočí PŘED
      zmenšením, takže cílová velikost se počítá z orientace po otočení
      (obrázek na šířku otočený o 90° se zmenšuje jako obrázek na
      výšku).</li>
  <li><b>Platnost (velikost a otočení)</b> — <b>Nastavení platí pro
      všechny</b>: změna velikosti nebo otočení se použije u všech
      obrázků v seznamu a zruší jejich případné vlastní nastavení.
      <b>Nastavení pouze pro aktuální</b>: změna se uloží jen obrázku,
      který je právě zobrazený v náhledu (ostatní zůstanou beze změny).
      Obrázek s vlastním nastavením má v seznamu připsáno
      „vlastní: velikost, otočení“; po kliknutí na jiný obrázek se v
      nastavení ukážou jeho hodnoty. Složka a postup při existujícím
      souboru jsou vždy společné.</li>
  <li><b>Postup v případě existujícího názvu souboru</b> — <b>Přepsat</b>
      nahradí existující soubor stejného jména, <b>Přejmenovat</b>
      automaticky předsadí "NEW_" před název, dokud není unikátní.</li>
  <li><b>Kam se uloží obrázky</b> — cílová složka (Downloads na
      počítači, nebo sdílená síťová složka). Tlačítkem <b>⚙ Spravovat
      umístění…</b> lze přidat i vlastní složky a později je zase
      odebrat.</li>
</ul>

<h3>Otočení a vždy JPEG</h3>
<p>Appka obrázek neotáčí podle EXIF — potřebuje-li otočit, zvolte
<b>Otočení obrázku</b> výše. Výstup je vždy JPEG (i z PNG/GIF/jiných
formátů), průhlednost se při převodu ztrácí (stejně jako u
Videorobotu).</p>

<h3>Fronta úkolů — víc obrázků najednou</h3>
<p>Ostrůvek <b>Fronta úkolů</b> má tři tlačítka: <b>Přidat</b> zařadí
každý právě načtený obrázek jako samostatný úkol a vyprázdní seznam —
hned tak jde začít načítat další obrázky. <b>Zobrazit</b> otevře okno
s přehledem fronty — tlačítkem <b>Odebrat vybrané</b> odstraníte jednu
položku, <b>Odstranit celou frontu</b> smaže všechny najednou; okno jde
zavřít i klávesou <b>Esc</b>. <b>Zpracovat</b> spustí všechny čekající
úkoly postupně na pozadí.</p>

<h3>Po dokončení</h3>
<p>Úspěšně vytvořený obrázek appka ověří (kodek, rozměry, neporušenost),
zaznamená do historie souborů a otevře na něm Finder/Průzkumník (pokud
je to zapnuté v horním pruhu appky — viz Nápověda BTM Videotoolbox). Při
chybě appka torzo/poškozený výstup sama smaže.</p>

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
