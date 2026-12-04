#include "NewsDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

namespace {

struct VersionEntry {
    const char *version;
    const char *changesHtml;
};

// Changelog appky — nejnovější verze první. Doplňuje se při každém
// vydání (viz CLAUDE.md, sekce "Verze") o stručný, uživatelsky
// srozumitelný popis toho, co se změnilo oproti předchozí verzi —
// ne surové commit zprávy.
const VersionEntry kChangelog[] = {
    {"0.2.24", R"HTML(
<li><b>Aplikace je open source</b> (GPL v3): zdrojový kód, instalátory i
    hlášení chyb jsou na GitHubu. <b>Aktualizace</b> se teď hledají přímo
    v GitHub Releases — stahují se po ověření podpisu, na macOS appka nabídne
    otevření stránky vydání.</li>
<li><b>Kontakt</b>: tlačítko otevře předvyplněný e-mail, nebo hlášení na
    GitHubu (appka už sama žádnou poštu neodesílá).</li>
<li><b>Převod videa do H264/H265</b>: nová volba <b>Změna délky videa</b>
    (zkrátit na 10 s useknutím nebo zrychlením, prodloužit zpomalením).
    U údajů o videu <b>bliká</b> délka a počet snímků, pokud neodpovídají
    standardu spotu (10 s, 300 snímků).</li>
<li>Délka videa se v údajích o videu zobrazuje přesně (např. 10.04 s) spolu
    s počtem snímků; odchylka od 10 s se hlásí už při rozdílu 1 ms.</li>
<li>Hlavní okno má 4 dlaždice vedle sebe stejné velikosti; po vstupu do
    nástroje se okno zúží.</li>
<li>Vestavěná cílová síťová složka „Spoty“ byla odstraněna — síťovou
    složku lze přidat tlačítkem <b>Spravovat umístění…</b>.</li>
<li><b>Obrázek na video (H.264)</b>: obrázky s šířkou nebo výškou 4096 px
    (např. 4096×2160) už nehlásí chybu — video má přesně zadané rozlišení.
    Takové velikosti se kódují přímo, bez dočasného MPEG-2 kroku.</li>
<li><b>Přehrávání a zdroje</b>: oprava zaseknutého přehrávače po otevření
    dalšího videa, hardwarové dekódování zvládne změnu rozlišení uprostřed
    videa, chyby čtení a dekódování se už nehlásí jako konec videa, správná
    snímková frekvence u videí s proměnným fps.</li>
<li><b>Zvuk při převodu</b>: zachovaný zvuk si ponechá začátek AAC stopy bez
    lupnutí, zvuk před začátkem videa se zahodí.</li>
<li><b>Bezpečnost a spolehlivost</b>: soubory se otevírají jen z disku (ne ze
    sítě), sdílené scénáře a pooly s odkazem na internetovou adresu se
    odmítnou, výsledné soubory se zapisují bezpečněji, kontrola aktualizace
    ověřuje kontrolní součet ze souboru na disku, dočasné soubory fungují i
    s diakritikou v cestě na Windows.</li>
<li><b>Fronta úkolů</b>: po odebrání posledního souboru zůstane tlačítko
    <b>Zpracovat úkoly ve frontě</b> aktivní.</li>
<li><b>Zmenšení výsledné velikosti</b>: přesnější výpočet rozměru videa při
    přizpůsobení do rámečku (např. 1920 px místo 1918 px).</li>
)HTML"},
    {"0.2.23", R"HTML(
<li><b>Zmenšení obrázků</b>: nová volba <b>Otočení obrázku</b> (bez otočení,
    doleva, doprava, o 180 stupňů) a volba <b>Platnost</b> — nastavení
    velikosti a otočení platí buď pro všechny obrázky v seznamu, nebo jen
    pro ten, který je právě v náhledu.</li>
<li><b>Aktualizace jsou podepsané</b>: appka před instalací ověří podpis
    instalátoru vydavatele, ne jen kontrolní součet. K instalátoru na sdílené
    složce patří i soubor <b>.sig</b>. Síťové spojení s časovým limitem —
    appka se při výpadku sítě už nezasekne a jde zavřít.</li>
<li>Vydání obsahuje i <b>dmg instalátor pro macOS</b> (Apple Silicon, nepodepsaný).</li>
<li>Při volbě <b>Přepsat</b> se původní soubor nahradí až po úspěšném
    zpracování — při chybě nebo zrušení zůstane beze změny.</li>
<li>Opravy kódování: video se zvukem v <b>H.265</b> zachová správné označení
    (<b>hvc1</b>) i rychlý start přehrávání, chyba při zápisu (plný disk, výpadek
    sdílené složky) už nenahradí hotový soubor poškozeným, zdroje s posunutým
    začátkem časové osy (např. MPEG-TS) nebo bez časových značek se zpracují
    od začátku, <b>Spojování videí</b> nepřijde o snímek na spoji.</li>
<li><b>LED Shopfront 31051</b>: pool médií je ukotvený v pravém sloupci okna,
    klik na soubor v Kontrole ho označí v poolu, nová tlačítka <b>Uložit</b> a
    <b>Načíst</b>, kontrola načítaného souboru, okno s poolem se vždy vejde na
    obrazovku, rychlejší zavírání a opravy tažení souborů.</li>
)HTML"},
    {"0.2.22", R"HTML(
<li>Karta <b>LED Shopfront 31051 → Tvorba obsahu</b>: pool médií je nově
    ukotvený v pravém sloupci okna (od horního okraje) a okno se o něj
    rozšíří; zbytek okna se neposouvá. Tlačítko <b>Pool médií</b> je v řádku
    podzáložek na pevném místě.</li>
<li>Kliknutí na blok nebo miniaturu v <b>Kontrole</b> zobrazí a označí
    příslušný soubor v poolu; označená položka má tmavě modrý rámeček
    a tučný název.</li>
<li>Nová tlačítka <b>Uložit</b> a <b>Načíst</b>: scénáře, pool a nastavení
    kódování se uloží do souboru <b>.json</b> a dají se znovu načíst.</li>
<li>Komplexní video i náhled ze scénářů, aktualizovaná nápověda a
    <b>dmg instalátor pro macOS</b> (Apple Silicon, nepodepsaný) u každého
    vydání.</li>
)HTML"},
    {"0.2.21", R"HTML(
<li>Obrázek na video pro <b>H.264</b> opět kóduje dvakrát po sobě (jako
    ve verzi 0.2.19), tentokrát navíc <b>s tichou zvukovou stopou</b>
    z verze 0.2.20 — nemáme prakticky možnost ověřit spolehlivost
    přehrávání napříč celou sítí přehrávačů, proto appka drží obě
    dosud ověřené pojistky najednou, i za cenu delšího kódování.
    <b>H.265</b> zůstává beze změny (jeden průchod, bez zvukové stopy —
    BrightSign přehrávače to nepotřebují).</li>
)HTML"},
    {"0.2.20", R"HTML(
<li>Oprava: video z obrázku (a několik dalších nástrojů) se u části
    zdrojů na Raspberry Pi/PiSignage přehrávačích pořád přehrálo jen
    z části (kolem sedmi až osmi sekund z deseti), i po opravě ve verzi
    0.2.19 — na vině nebyl obsah snímků, ale zdokumentovaná chyba
    přehrávače <b>omxplayer</b>: bez zvukové stopy si neumí správně
    časovat přehrávání. Appka teď ke každému <b>H.264</b> výstupu bez
    zvuku domuxuje tichou zvukovou stopu (žádný slyšitelný zvuk, video
    se nijak nemění) — platí pro Obrázek na video, Převod H264/H265,
    Spojování videí, Videowall, Zkrácení a prodloužení videa i LED
    prstenec. <b>H.265</b> touhle chybou netrpěl (BrightSign přehrávače
    ji nemají) a zůstává beze změny. Dvouprůchodové kódování z verze
    0.2.19 už není potřeba — Obrázek na video se vrátil na rychlejší
    jeden průchod.</li>
)HTML"},
    {"0.2.19", R"HTML(
<li>Nová dlaždice <b>Test spotu pro totem 31015</b> — vložíte obrázek
    nebo video 1920×1080 px a appka pod ním rovnou ukáže, jak bude
    grafika vypadat na horní a dolní polovině totemu (1920×540 px
    každá). Čistý náhled, video jde i přehrát; appka nic neukládá.</li>
)HTML"},
    {"0.2.18", R"HTML(
<li>Oprava: přednastavené rozlišení (FullHD, 4K, 1280×1024, 1920×870)
    bylo ve čtyřech nástrojích (Obrázek na video, Spojování videí,
    Převod H264/H265, Náhledy videa) natvrdo definované na šířku — u
    zdroje na výšku appka nikdy nevyužila celou výšku rámečku a výsledek
    byl zbytečně úzký. Appka teď rámeček podle orientace zdroje (po
    otočení) automaticky prohodí.</li>
<li>Roletka rozlišení ve všech čtyřech nástrojích rovnou ukazuje
    <b>skutečný</b> výsledný rozměr pro aktuální zdroj a otočení, ne jen
    natvrdo napsaný popisek — hodnoty se živě mění při změně otočení
    i při přepnutí na jiný vložený soubor.</li>
)HTML"},
    {"0.2.17", R"HTML(
<li>Appka teď po vytvoření souboru otevírá Finder/Průzkumník jen pokud
    chcete — v horním pruhu (nad obsahem appky) přibylo zaškrtávátko
    <b>Otevřít složku po vytvoření</b> a tlačítko <b>Otevřít cílovou
    složku</b> pro okamžité otevření kdykoli, i bez čekání na dokončení.
    Platí to napříč všemi nástroji najednou, appka si nastavení pamatuje
    i po restartu. Na hlavní stránce a u nástrojů bez výstupu se
    nezobrazuje vůbec.</li>
<li>Oprava: appka byla v tmavém systémovém režimu (macOS/Windows) skoro
    nečitelná — část textu zbělala podle systému, ale pozadí zůstalo
    světlé. Appka teď má vždy světlý vzhled bez ohledu na systémové
    nastavení.</li>
<li>Otočené přehrávání videa (Spojování videí, Video na GIF, Zkrácení
    a prodloužení videa, Náhledy videa) je plynulejší — otočení teď
    dělá grafická karta, ne opakovaná kopie celého snímku na CPU.</li>
<li>Spojování videí: výchozí název výstupu bere z posledního zdroje jen
    4 znaky (dřív 5, stejně jako u ostatních).</li>
<li>Porovnání videí zobrazuje i velikost souboru, pod datovým tokem.</li>
)HTML"},
    {"0.2.16", R"HTML(
<li>Oprava: u části obrázků se video na přehrávačích Raspberry Pi pořád
    ukončilo kolem osmé sekundy z deseti, u jiných zase naskočila černá
    obrazovka. Ukázalo se, že za obojím stojí jedno a totéž nastavení —
    strop na okamžitý datový tok, který appka při kódování používala.
    Příliš volný strop nechá vzniknout snímky, jaké přehrávač vůbec
    nenačte (černá obrazovka); příliš přísný zas osekává snímky, bez
    kterých přehrávač video nedohraje do konce. Appka teď hlídá jen
    velikost jednotlivého snímku, ne datové špičky celkově. Ověřeno na
    deseti reálných předlohách včetně těch, na kterých obě chyby
    vznikly.</li>
<li>Videa z obrázku jsou tím pádem větší (kolem 3–4,5 MB místo 2–3 MB
    za deset sekund FullHD) — pro přehrávače v síti to není potíž,
    referenční soubory z Adobe Premiere mívají kolem 7 MB.</li>
)HTML"},
    {"0.2.15", R"HTML(
<li>Oprava: video vyrobené z obrázku se na přehrávačích Raspberry Pi
    přehrálo jen zhruba z osmi desetin a pak skončilo — desetisekundové
    video hrálo asi osm sekund. Příčinou bylo, že takové video tvořily
    naprosto totožné snímky, s čímž si přehrávač neporadí. Appka teď do
    prvních necelých dvou sekund vkládá nepatrné, okem nerozeznatelné
    odlišnosti mezi snímky; zbytek videa zůstává čistý obrázek v plné
    kvalitě.</li>
<li>Videa z obrázku se nově kódují dvouprůchodově na 6 Mbit/s (dřív
    konstantní kvalita s bitrate stropem) — kódování trvá zhruba
    dvakrát déle, výsledek je ale vyrovnanější. Ostatních nástrojů
    appky se změna netýká.</li>
)HTML"},
    {"0.2.14", R"HTML(
<li>Oprava: video z appky (H.264/H.265) mohlo na některých levných/
    hardwarových přehrávačích (typicky Raspberry Pi signage playery)
    přehrát jen část délky a pak se rozbít — appka teď při kódování drží
    bezpečný počet B-snímků za sebou, který takové přehrávače spolehlivě
    zvládnou.</li>
<li>Karta <b>Prozkoumat video</b> nově ukazuje skutečný nejdelší řetězec
    B-snímků, zjištěný přímo z obrazového proudu (spolehlivější než údaj
    z hlavičky souboru).</li>
<li>Nová dlaždice <b>LED prstenec</b> má přepracovanou animovanou
    ikonu — zploštělý prstenec s barevným obsahem obíhajícím dokola.</li>
<li>Karta <b>Náhledy videa</b> má nové tlačítko <b>Zastavit</b>; oprava:
    po dohrání videa do konce nešlo na některých souborech znovu spustit
    přehrávání od začátku (týkalo se všech karet s přehrávačem).</li>
<li>Posuvník pozice přehrávání je na kartách <b>Prozkoumat video</b>
    a <b>Zkrácení a prodloužení videa</b> teď hned pod náhledem, ne až
    pod seznamem vložených souborů.</li>
)HTML"},
    {"0.2.13", R"HTML(
<li>Nová dlaždice <b>LED prstenec</b> — z FullHD zdroje se čtyřmi
    segmenty 720×240 vyrobí finální video pro kruhový LED přehrávač a tři
    kontrolní náhledy (celý prstenec, spoj zblízka, spoj ve smyčce).</li>
<li>Roletka <b>Zkontrolovat grafiku / Upravit grafiku</b> rozlišuje
    čistou kontrolu zdroje (bez přeskládání, bez finálního videa) od
    reálné přípravy pro přehrávač (segmenty se přeskládají).</li>
<li>Checkboxy pro výběr, které ze čtyř výstupů se mají vyrobit, a
    společné pole pro přejmenování výstupů celé vložené dávky.</li>
)HTML"},
    {"0.2.11", R"HTML(
<li>V roletce <b>Kam se uloží…</b> teď lze přes tlačítko <b>⚙ Spravovat
    umístění…</b> přidávat vlastní cílové složky (kromě složky
    Downloads) a později je zase odebrat — napříč všemi nástroji
    appky.</li>
<li>Oprava: přepnutí mezi vloženými videi/obrázky a tlačítko Reset
    nastavení někdy nechalo výchozí hodnotu v roletce červeně
    podbarvenou místo zeleně.</li>
<li>Oprava: tlačítko Reset nastavení nepřepisovalo zapamatované
    hodnoty — po restartu appky se tak vrátily hodnoty nastavené před
    resetem.</li>
<li>Přejmenování volby "Zrychlit video" na "Zrychlit nebo zpomalit
    video" ve Zkrácení a prodloužení videa — přesnější popis
    chování.</li>
)HTML"},
    {"0.2.10", R"HTML(
<li>Nová dlaždice <b>Náhledy videa</b> — vyberte konkrétní snímek z videa
    (přehrání/pozastavení, posuvník, otočení) a uložte ho jako JPEG,
    s volbou velikosti, kvality, cílové složky a názvu souboru.</li>
<li>Průběh zpracování se na Windows teď zobrazuje i v ikoně appky na
    hlavním panelu (taskbar) — stejně jako už fungovalo v Docku na macOS.</li>
<li><b>Historie vytvořených souborů</b> se teď ve výchozím stavu řadí
    od nejnovějšího souboru.</li>
)HTML"},
    {"0.2.9", R"HTML(
<li>Oprava: kontrola aktualizací na Windows mohla hlásit „Winsock was
    not initialized" a aktualizace vůbec neproběhla — doladění nového
    způsobu připojení ke sdílené složce zavedeného v předchozí verzi.</li>
)HTML"},
    {"0.2.8", R"HTML(
<li>Kontrola a stažení aktualizace ze sdílené síťové složky teď funguje
    spolehlivě i uživatelům, kteří mají k firemnímu serveru zároveň
    otevřené vlastní síťové připojení — dřív appka v tomhle případě
    hlásila, že sdílená složka není dostupná.</li>
<li>Interní: sjednocené ověřování vytvořených souborů a sdílené styly
    toolbaru napříč nástroji appky (bez dopadu na chování).</li>
)HTML"},
    {"0.2.6", R"HTML(
<li>Po přidání úkolu do fronty se hlavní tlačítko přejmenuje na
    „Zpracovat úkoly ve frontě" — samostatné tlačítko „Zpracovat" ve
    frontě úkolů appka už nemá.</li>
<li>Titulek okna teď ukazuje verzi appky; dialog <b>Novinky</b> je od
    téhle verze skutečný přehled změn po jednotlivých vydáních a po
    aktualizaci se otevře automaticky.</li>
<li>Oprava: převod videa (i Videowall) mohl u některých zdrojů skončit
    falešným hlášením „soubor je pravděpodobně poškozený", i když byl
    výstup v pořádku.</li>
)HTML"},
    {"0.2.5", R"HTML(
<li>Odesílání kontaktního formuláře e-mailem přímo z appky.</li>
<li>Hromadné vkládání víc souborů najednou do nástrojů <b>Spojování
    videí</b>, <b>Zkrácení a prodloužení videa</b> a <b>Převod videa do
    H264/H265</b>, s nastavením zvlášť pro každý zdroj.</li>
<li>Hromadné vkládání víc souborů do nástrojů <b>Prozkoumat video</b> a
    <b>Obrázek na video</b>.</li>
)HTML"},
    {"0.2.4", R"HTML(
<li>Aktualizace appky přímo z appky — Nápověda → Zkontrolovat
    aktualizace… (přes firemní síťovou sdílenou složku).</li>
<li>Nastavitelná cílová délka a způsob zkrácení u nástroje
    <b>Zkrácení a prodloužení videa</b>.</li>
<li>Sjednocené ostrůvky tlačítek (Zpět, hlavní akce, fronta) napříč
    všemi kartami.</li>
<li>Roletka s otočením i u nástroje <b>Video na GIF</b>.</li>
<li>Opravy: výpočet H.264/H.265 levelu podle snímkové frekvence,
    čitelnost roletek v tmavém režimu Windows, politika "Přejmenovat"
    u kolize s výchozím zdrojem.</li>
)HTML"},
    {"0.2.3", R"HTML(
<li>Oprava: appka na Windows postrádala softwarový H.264/H.265
    encoder.</li>
)HTML"},
    {"0.2.2", R"HTML(
<li>Oprava chyby v kompilaci appky pro Windows.</li>
)HTML"},
    {"0.2.1", R"HTML(
<li>Souhrnné opravy stability a robustnosti appky (práce se
    souborovými cestami s diakritikou, práce s pamětí).</li>
)HTML"},
    {"0.2.0", R"HTML(
<li>Nová dlaždice <b>Zkrácení nebo prodloužení videa</b>.</li>
<li>Nová dlaždice <b>Video na GIF</b>.</li>
<li>Nová dlaždice <b>Zmenšení obrázků</b>.</li>
<li>Tlačítko rychlého návratu nahoru a formulář <b>Kontakt</b> na
    launcheru.</li>
<li>Opravy: opětovné přehrání videa po dohrání do konce, přesnější
    ověření výstupu (délka a počet snímků musí sedět přesně), uložení
    šířky sloupců v historii vytvořených souborů.</li>
)HTML"},
    {"0.1.0", R"HTML(
<li>První vydaná verze appky.</li>
)HTML"},
};

} // namespace

NewsDialog::NewsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Novinky — BTM Videotoolbox");
    resize(640, 560);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    QString html = "<h1>Novinky</h1>\n";
    for (const auto &entry : kChangelog) {
        const bool isCurrent = QString(entry.version) == QString(APP_VERSION);
        html += QString("<h2>Verze %1%2</h2>\n<ul>%3</ul>\n")
                    .arg(entry.version)
                    .arg(isCurrent ? " (aktuální)" : "")
                    .arg(entry.changesHtml);
    }
    html += R"HTML(
<hr>
<p style="color:#666;">Tenhle seznam se doplňuje s každým vydáním.</p>
)HTML";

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
