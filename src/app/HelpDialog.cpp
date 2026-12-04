#include "HelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

HelpDialog::HelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Porovnání videí");
    resize(720, 760);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Porovnání videí</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Porovnání videí" porovnává <b>dva videosoubory</b> a zjišťuje, zda jsou
<b>obsahově shodné</b>. Hodí se například pro kontrolu, že dvě verze reklamního
spotu obsahují stejný obraz, i když se liší kodekem, snímkovou frekvencí nebo
mírou komprese. Zároveň vypíše technické parametry obou videí a upozorní
na odchylky od očekávaného standardu.</p>

<h2>Podporované formáty</h2>
<p>Otevřít lze běžné videokontejnery:</p>
<ul>
  <li><b>MP4</b>, <b>MKV</b>, <b>AVI</b>, <b>WebM</b>, <b>MOV</b>, <b>M4V</b>,
      <b>MPG/MPEG</b>, <b>WMV</b>, <b>FLV</b></li>
</ul>
<p>Dekódování probíhá přes knihovny FFmpeg, které jsou součástí aplikace —
není potřeba nic doinstalovávat.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Načtěte <b>levé</b> a <b>pravé</b> video — tlačítky nahoře, nebo je
      jednoduše <b>přetáhněte myší</b> (drag &amp; drop) do příslušné poloviny okna.</li>
  <li>Videa si můžete pustit tlačítkem <b>Přehrávat</b>; obě běží synchronně.
      Posuvníkem <b>Pozice</b> lze přeskakovat po snímcích (funguje i myš a šipky
      na klávesnici). U posuvníku se zobrazuje aktuální snímek a čas.</li>
  <li>Klikněte na <b>Porovnat</b>. Karta projde obě videa a vyhodnotí shodu.</li>
</ol>

<h2>Údaje o videu</h2>
<p>Pod každým videem se zobrazují jeho parametry: název, rozlišení, délka,
snímková frekvence (FPS), kodek, datový tok (bitrate) a přítomnost zvuku.
Pokud se hodnota liší od očekávaného standardu, je u ní poznámka a při
porovnání dvou videí se <b>odlišné hodnoty podbarví červeně</b>.</p>
<p>Délka se vypisuje podle skutečné hodnoty v sekundách (celé číslo, nebo i s
desetinami, setinami či tisícinami, např. <b>10.04 s</b>) a doplňuje ji
celkový počet snímků. Rozdíl v délce nebo v počtu snímků mezi videi se
podbarví červeně.</p>
<p>Očekávaný standard: rozlišení <b>1920 × 1080</b>, <b>30 FPS</b>, kodek
<b>H.264</b>, délka přesně <b>10 sekund</b> (<b>300 snímků</b>, bez tolerance —
poznámka se zobrazí už při rozdílu 1 ms nebo jednoho snímku), <b>bez zvuku</b>,
datový tok do 6 Mbit/s (tolerováno do 10 Mbit/s).</p>

<h2>Jak funguje porovnávání</h2>
<p>Karta z obou videí odebírá snímky <b>každých 0,05 sekundy</b> a porovnává
odpovídající dvojice. Klíčové je, že nehledá rozdíly v <b>kvalitě komprese</b>,
ale v <b>obsahu</b> — jiný text, jiná grafika, jiné objekty.</p>
<p>Každý snímek se rozdělí do <b>mřížky 8 × 8 polí</b> a shoda se počítá zvlášť
pro každé pole. Rozhoduje <b>nejhorší pole</b>, nikoli průměr přes celý obraz.
Díky tomu se odhalí i malá lokální změna (například jiný nápis v rohu), která by
se v průměru přes celý snímek „ztratila". Naopak drobný kompresní šum rozprostřený
po celé ploše shodu nesrazí.</p>
<p>Podobnost každé dvojice snímků se skládá ze tří metrik:</p>
<ul>
  <li><b>SSIM</b> (strukturální podobnost) — 40 %</li>
  <li><b>Histogram</b> (rozložení barev) — 20 %</li>
  <li><b>Perceptuální hash</b> (obsahový otisk odolný vůči kompresi) — 40 %</li>
</ul>
<p>Videa se vyhodnotí jako <b>identická</b>, pokud je průměrná shoda alespoň
96 % a zároveň se v žádném místě neobjeví výrazný lokální rozdíl. Porovnávání
navíc běží paralelně napříč všemi dostupnými jádry procesoru.</p>

<h2>Výsledky porovnání</h2>
<ul>
  <li><b>Procento podobnosti</b> a slovní verdikt (zeleně „identická",
      červeně „nejsou identická").</li>
  <li>Pokud jsou videa <b>identická</b>, žádný náhled se nezobrazuje —
      není co ukazovat, když se videa neliší.</li>
  <li>Pokud videa <b>nejsou identická</b>, zobrazí se <b>jeden náhled</b>
      nejrozdílnějšího místa s pixely, které se liší, <b>blikajícími
      červeně</b>. Časová osa obou přehrávačů se zároveň automaticky
      přesune přesně na tenhle nejrozdílnější okamžik, takže si rozdíl
      můžete rovnou prohlédnout i v přehrávačích.</li>
  <li><b>Kliknutím na náhled</b> se otevře <b>detailní zvětšení</b> v plném
      rozlišení, opět s blikajícím zvýrazněním rozdílů.</li>
</ul>

<h2>Hardwarová akcelerace</h2>
<p>Dekódování využívá hardwarovou akceleraci grafické karty, pokud je dostupná
(Apple VideoToolbox, NVIDIA CUDA, Intel QuickSync). Když k dispozici není,
program se automaticky přepne na softwarové dekódování — funguje tedy vždy.</p>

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
