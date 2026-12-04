#include "TotemTestHelpDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPushButton>

#ifndef APP_VERSION
#define APP_VERSION "0.0"
#endif

TotemTestHelpDialog::TotemTestHelpDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Nápověda — Test spotu pro totem 31015");
    resize(700, 600);

    auto browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(false);
    browser->setStyleSheet("QTextBrowser { padding: 8px; }");

    const QString html = QString(R"HTML(
<h1>Test spotu pro totem 31015</h1>
<p><i>BTM Videotoolbox, verze %1</i></p>

<h2>K čemu tenhle nástroj slouží</h2>
<p>Karta ukáže, <b>co se z grafiky nebo videa zobrazí na jednotlivých
částech totemu</b>. Zdroj má rozlišení 1920×1080 px; z každého zdroje
appka zobrazí <b>viditelnou část</b> (horní polovinu) a <b>neviditelnou
část</b> (dolní polovinu), každou v rozlišení 1920×540 px. Náhledy jsou
otočené o 90° doleva (na výšku) a leží vedle sebe. Tak jde předem
zkontrolovat, jestli se důležitý obsah neřeže nebo nepřekrývá s hranicí
mezi polovinami.</p>

<h2>Jak kartu používat</h2>
<p>Tlačítko <b>Průvodce</b> v pravém horním rohu krok za krokem ukáže, jak nástroj použít.</p>
<ol>
  <li>Vložte <b>obrázek nebo video</b> do plochy <b>Horní polovina</b>
      nebo <b>Spodní polovina</b> — tlačítkem <b>Vložit soubor</b> u dané plochy (stejně jde soubor vyměnit),
      přetažením myší do plochy, nebo kliknutím na prázdnou plochu.
      Stačí vložit jen jednu z nich. Zdroj musí mít přesně
      <b>1920×1080 px</b> — jiné rozlišení appka odmítne a napíše, jaké
      soubor skutečně má.</li>
  <li>Pod plochami se ihned zobrazí náhledy. Náhledy souboru ze spodní
      plochy navazují bez mezery pod náhledy souboru z horní plochy.</li>
  <li>Videa z obou ploch se přehrávají společně tlačítky
      <b>Přehrát/Pozastavit</b> a <b>Zastavit</b>; jediný posuvník
      <b>Pozice</b> posouvá obě videa naráz na stejný snímek.</li>
</ol>

<h2>Co karta nedělá</h2>
<p>Je to čistě náhled — nic se neukládá ani nekóduje, zdrojový soubor
zůstává beze změny. Zobrazené poloviny jsou zmenšené, aby
se vešly na obrazovku; data i poměr stran (1920×540) zůstávají zachované.</p>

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
