#include "ImageToVideoHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

ImageToVideoHelpDialog::ImageToVideoHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Obrázek na video");
    resize(720, 760);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Obrázek na video</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta "Obrázek na video" vezme jeden statický obrázek a vyrobí z něj
<b>MP4 video</b> zadané délky (obrázek se po celou dobu jen opakuje beze
změny) — typicky pro digital signage a mediaplayery, které umí přehrávat
jen video, ne obrázky.</p>

<h2>Podporované formáty obrázků</h2>
<p>Otevřít lze všechny běžné obrázkové formáty, které umí přečíst Qt
(JPG, PNG, BMP, TIFF, WebP a další). <b>EXIF orientace se záměrně
ignoruje</b> — obrázek se zobrazí i zakóduje přesně tak, jak jsou pixely
fyzicky uložené v souboru, bez automatického otočení podle metadat.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Vložte jeden nebo víc obrázků najednou tlačítkem <b>Vložit obrázky</b>
      (dialog pro výběr souborů umí označit víc souborů zároveň), nebo
      je <b>přetáhněte myší</b> do plochy náhledu — funguje i pro víc
      souborů najednou. Vložené obrázky se zobrazí v seznamu pod
      náhledem.</li>
  <li><b>Klik na kterýkoli obrázek v seznamu</b> ho zobrazí v náhledu a
      zpřístupní <b>jeho vlastní nastavení</b> v roletkách níž (otočení,
      rozlišení, délka, kodek, cílová složka i název výstupního souboru)
      — každý vložený obrázek si tak může nést jinou délku i nastavení
      než ostatní. Nepotřebný obrázek odeberete tlačítkem <b>Odebrat
      vybrané</b>.</li>
  <li>Klikněte na <b>Vytvořit video</b> — zpracují se <b>všechny aktuálně
      vložené obrázky najednou</b>, každý s jeho vlastním nastavením,
      nebo použijte frontu pro hromadné zařazení další skupiny obrázků
      (viz níže).</li>
</ol>

<h2>Nastavení převodu</h2>
<ul>
  <li><b>Otočení obrázku do videa</b> — otočí náhled i výsledné video
      o 90°/180°, beze změny EXIF ani původního souboru.</li>
  <li><b>Změna rozlišení</b> — "Originální" beze změny, nebo "FullHD" /
      "4K" / "1280×1024" / "1920×870". Obrázek se přizpůsobí zvolenému
      rozlišení se zachováním poměru stran (zmenší i zvětší, podle toho,
      co je potřeba) — appka ho nikdy neroztáhne mimo tenhle rámeček ani
      neořízne. U obrázku <b>na výšku</b> appka rámeček automaticky
      prohodí (např. "FullHD" pak znamená rámeček 1080×1920, ne
      1920×1080), takže se otočené i portrétní zdroje využijí naplno.
      Roletka rovnou v závorce/textu ukazuje <b>skutečný</b> výsledný
      rozměr pro aktuální obrázek a jeho otočení — u zdroje s jiným
      poměrem stran, než má zvolený rámeček, bude výsledek menší než
      nominální rozměr rámečku. Pokud by se obrázek musel
      <b>zvětšit</b>, appka na to upozorní — zvětšený obraz může být
      rozmazaný.</li>
  <li><b>Délka videa</b> — 5 až 60 sekund.</li>
  <li><b>Kam se uloží videosoubor</b> — složka Downloads. Tlačítkem
      <b>⚙ Spravovat umístění…</b> lze přidat vlastní složky (třeba
      síťové) a později je zase odebrat.</li>
  <li><b>Název souboru</b> — přednastavený podle jména obrázku (s příponou
      .mp4, kterou appka sama doplní/opraví, pokud napíšete jinou nebo
      žádnou). Pokud v cílové složce už soubor stejného jména existuje:
      při volbě "Přepsat" se objeví červené upozornění, že bude přepsán;
      při volbě "Přejmenovat" appka název sama upraví s předponou
      <b>NEW_</b>, ať k přepsání nedojde.</li>
  <li><b>Kodek pro video</b> — H264 (výchozí, nejširší kompatibilita se
      starými/levnými přehrávači) nebo H265/HEVC (menší soubor při
      podobné kvalitě, vhodné i pro modernější signage přehrávače).</li>
</ul>

<h2>Průběh kódování</h2>
<p>Kódování běží na pozadí, appka zůstává celou dobu použitelná. Zobrazí
se okno s <b>procentem průběhu</b> a odhadem zbývajícího času, a dvě
tlačítka:</p>
<ul>
  <li><b>Pozastavit / Pokračovat</b> — dočasně zastaví a znovu spustí
      kódování.</li>
  <li><b>Zrušit</b> — okamžitě kódování ukončí a rozpracovaný (nedokončený)
      soubor smaže, ať ve výstupní složce nezůstane torzo.</li>
</ul>

<h2>Fronta úkolů — víc obrázků najednou</h2>
<p>Ostrůvek <b>Fronta úkolů</b> má tři tlačítka. <b>Přidat</b> zařadí
<b>všechny aktuálně vložené obrázky</b> do fronty najednou, každý s
jeho vlastním nastavením, a vyprázdní seznam — hned tak jde vložit
další skupina obrázků. <b>Zobrazit</b> otevře okno s přehledem fronty —
tlačítkem <b>Odebrat vybrané</b> odstraníte jednu položku, <b>Odstranit
celou frontu</b> smaže všechny najednou; okno jde zavřít i klávesou
<b>Esc</b>. Tlačítkem <b>Zpracovat</b> se všechny položky zakódují
postupně na pozadí (průběh ukazuje, která položka ve frontě se právě
zpracovává, např. "2/5"). Zrušení během zpracování fronty zruší
<b>celou zbývající frontu</b>, ne
jen aktuální položku.</p>

<h2>Po dokončení</h2>
<p>Každý úspěšně vytvořený soubor appka ještě <b>ověří</b> (přečte celý
a zkontroluje, že odpovídá očekávanému kodeku a délce) — pokud by byl
z nějakého důvodu poškozený, appka to oznámí a soubor rovnou smaže; obrázek
i nastavení přitom zůstávají beze změny, takže lze zkusit znovu. Po
úspěšném dokončení se otevře Finder/Průzkumník s označeným výsledným
souborem (u fronty s tím, který byl zpracován jako poslední) — pokud je to
zapnuté v horním pruhu appky (viz Nápověda BTM Videotoolbox).</p>

<h2>Technické nastavení kódování</h2>
<p>Cílem je maximální spolehlivost přehrávání na starších a levnějších
zařízeních (Raspberry Pi, levné Android mediaplayery, LG WebOS, Samsung
Tizen), proto:</p>
<ul>
  <li><b>H.264 High profile</b> / <b>H.265 Main profile</b> (s HEVC
      korektně označeným jako "hvc1", ne výchozím "hev1", ať ho přehrávače
      rozpoznají), úroveň (level) se dopočítává podle skutečného
      rozlišení videa.</li>
  <li><b>Dvouprůchodové kódování na 6 Mbit/s (ABR, ne konstantní
      kvalita/CRF)</b> — první průchod obraz analyzuje, druhý podle toho
      rozdělí datový tok. Trvá to zhruba dvakrát déle než jednoprůchodové,
      ale je to nutná podmínka, aby video na Raspberry Pi/omxplayer hrálo
      spolehlivě celou nastavenou délku — ověřeno kontrolovaným testem na
      reálném zařízení (160 ze 160 přehrání celá, i přes skutečný playlist
      PiSignage). Desetisekundové FullHD video tak vyjde zhruba na
      7–7,5 MB — víc, než dřív dávalo konstantní-kvalitní kódování, ale
      je to cena za spolehlivé přehrání do konce.</li>
  <li><b>Strop na velikost jednotlivého snímku</b> (zhruba 1,5 MB u
      H.264, 1 MB u H.265) — větší snímek hardwarový dekodér na Raspberry
      Pi nenačte a video se pak nepřehraje vůbec (černá obrazovka).</li>
  <li><b>Nepatrné odlišnosti mezi snímky v úvodu videa</b> — první
      necelé dvě sekundy nejsou tvořené zcela totožnými snímky, ale
      několika verzemi obrázku s mírně odlišnou kompresí. Zní to
      podivně, ale je to nutné: přehrávače na Raspberry Pi nedohrají
      video až do konce, pokud jsou všechny jeho snímky naprosto
      identické (skončí zhruba o dvě sekundy dřív). Rozdíly jsou okem
      nerozeznatelné a zbytek videa (přes 85 % délky) tvoří čistý,
      nedotčený obrázek.</li>
  <li><b>U H.264 se video vyrábí DVAKRÁT po sobě</b> — appka nejdřív
      vytvoří video popsaným postupem, ale jen jako <b>dočasné</b>, a
      hned ho stejným enkodérem jako karta "Převod videa do H264/H265"
      znovu překóduje na konečný soubor — na rozdíl od té karty (tam je
      výchozí konstantní kvalita/CRF) ale tenhle druhý průchod běží jako
      dvouprůchodové ABR z bodu výš. Appka proto video u H.264 vyrábí
      zhruba dvakrát déle. U H.265 tenhle krok navíc není — BrightSign
      přehrávače nepotřebují druhý průchod.</li>
  <li><b>Velká rozlišení u H.264</b> — strana, která je násobkem 4096 px
      (např. 4096×2160) nebo větší než 16383 px, jde přímo jedním
      kódováním (dvouprůchodové ABR), bez dočasného MPEG-2 kroku, který
      takový rozměr nepřijme. Rozlišení videa zůstane přesně podle
      zadání. Taková videa se na Raspberry Pi/omxplayer stejně nepřehrávají,
      takže vynechaný krok na nich nezáleží.</li>
  <li><b>30 FPS, +faststart</b> (soubor je streamovatelný od prvního
      bajtu).</li>
  <li>Kódování běží čistě softwarově (bez HW akcelerace grafické karty)
      — hardwarové enkodéry (VideoToolbox, NVENC, QuickSync) dávají
      jiný výsledek než ověřená kombinace nastavení výš, proto se pro
      tenhle nástroj záměrně nepoužívají.</li>
</ul>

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
