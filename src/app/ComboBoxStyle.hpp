#pragma once

#include <QComboBox>
#include <QAbstractItemView>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QStyleOptionViewItem>
#include <QModelIndex>
#include <QColor>
#include <QSettings>
#include <QString>
#include <QObject>
#include <algorithm>

// Vykreslování položek v otevřené roletce.
//
// Proč vlastní delegát a ne stylesheet: jakmile má QComboBox stylesheet
// s `background-color` (potřebný pro obarvení zavřené roletky), Qt jím
// vyplní i řádek pod kurzorem v popupu — ten pak dostal barvu zavřené
// roletky místo své vlastní a k tomu systémové BÍLÉ písmo, které bylo na
// světlém podkladu nečitelné. Ověřeno měřením pixelů: žádná varianta
// stylesheetu (ani na popup view, ani přes potomkovský selektor) to
// nepřebila; paleta opravila jen barvu písma, ne pozadí.
//
// Delegát kreslí vše sám, takže na tom stylesheet nemá podíl: řádek si
// drží svou zelenou/červenou, položka pod kurzorem se jen jemně ztmaví a
// zvýrazní tučným ČERNÝM písmem, a "✓" u právě vybrané hodnoty zůstává.
class ComboItemDelegate : public QStyledItemDelegate {
public:
    explicit ComboItemDelegate(QComboBox *combo)
        : QStyledItemDelegate(combo), m_combo(combo) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        const QColor background = index.data(Qt::BackgroundRole).value<QColor>();
        const bool enabled = index.flags() & Qt::ItemIsEnabled;
        const bool hovered = enabled && (option.state & QStyle::State_Selected);

        painter->save();
        if (background.isValid()) {
            painter->fillRect(option.rect, background);
        }
        if (hovered) {
            painter->fillRect(option.rect, QColor(0, 0, 0, 28));
        }

        QFont font = option.font;
        font.setBold(hovered);
        painter->setFont(font);
        // Zakázaná položka (nedostupná pro aktuální zdroj) zešedne, ať je
        // vidět, že ji nejde vybrat.
        painter->setPen(enabled ? QColor(0, 0, 0) : QColor(140, 140, 140));

        if (index.row() == m_combo->currentIndex()) {
            painter->drawText(option.rect.adjusted(kCheckMargin, 0, 0, 0),
                              Qt::AlignVCenter | Qt::AlignLeft, "✓");
        }
        painter->drawText(option.rect.adjusted(kTextMargin, 0, -6, 0),
                          Qt::AlignVCenter | Qt::AlignLeft,
                          index.data(Qt::DisplayRole).toString());
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setWidth(size.width() + kTextMargin);  // místo pro "✓" vlevo
        return size;
    }

private:
    static constexpr int kCheckMargin = 8;
    static constexpr int kTextMargin = 30;
    QComboBox *m_combo;
};

// Podbarví položky v roletce — výchozí hodnota světle zelená, ostatní
// možnosti světle červená. Platí jak pro otevřený seznam (Qt::BackgroundRole
// položek, vykreslený přes ComboItemDelegate), tak pro zavřenou roletku
// (stylesheet pozadí celého QComboBoxu, přebarvovaný při každé změně
// výběru) — vizuální nápověda napříč všemi dlaždicemi (viz CLAUDE.md,
// "Jednotný vzhled napříč dlaždicemi"), volá se vždy hned po naplnění
// roletky přes addItems().
inline void applyComboDefaultHighlight(QComboBox *combo, int defaultIndex) {
    static const QColor kDefaultBg(223, 240, 216);  // světle zelená
    static const QColor kOtherBg(248, 215, 218);    // světle červená

    for (int i = 0; i < combo->count(); ++i) {
        combo->setItemData(i, i == defaultIndex ? kDefaultBg : kOtherBg, Qt::BackgroundRole);
    }

    if (QAbstractItemView *view = combo->view()) {
        view->setItemDelegate(new ComboItemDelegate(combo));
    }

    auto updateClosedBoxColor = [combo, defaultIndex] {
        const QColor &bg = combo->currentIndex() == defaultIndex ? kDefaultBg : kOtherBg;
        // Explicitní color: — bez něj zdědí text systémovou barvu z palety.
        // Ve světlém režimu to náhodou vyšlo tmavé (čitelné), ale v tmavém
        // režimu Windows je systémová barva bílá — bílé písmo na světle
        // zelené/červené bylo prakticky nečitelné. Stejná černá jako
        // v ComboItemDelegate::paint() pro otevřený seznam, ať zavřená
        // i otevřená roletka vypadají konzistentně bez ohledu na téma OS.
        combo->setStyleSheet(QString("QComboBox { background-color: rgb(%1, %2, %3); color: black; }")
            .arg(bg.red()).arg(bg.green()).arg(bg.blue()));
    };
    updateClosedBoxColor();
    QObject::connect(combo, &QComboBox::currentIndexChanged, combo, updateClosedBoxColor);
}

// Přebarví zavřenou roletku podle aktuálního indexu vůči výchozímu —
// pro případy, kdy se index nastavuje přes QSignalBlocker (přepnutí
// aktivního zdroje, reset nastavení), takže se currentIndexChanged
// nevypálí a stylesheet z applyComboDefaultHighlight() by jinak zůstal
// podbarvený podle předchozí hodnoty. Volat vždy hned po takovém
// blokovaném setCurrentIndex().
inline void refreshComboDefaultHighlight(QComboBox *combo, int defaultIndex) {
    static const QColor kDefaultBg(223, 240, 216);  // světle zelená
    static const QColor kOtherBg(248, 215, 218);    // světle červená
    const QColor &bg = combo->currentIndex() == defaultIndex ? kDefaultBg : kOtherBg;
    combo->setStyleSheet(QString("QComboBox { background-color: rgb(%1, %2, %3); color: black; }")
        .arg(bg.red()).arg(bg.green()).arg(bg.blue()));
}

// Bezpečně obnoví index roletky z QSettings — ořízne na platný rozsah
// (0..count()-1), ať uložená hodnota z dřívějšího počtu položek (nabídka se
// mezi verzemi appky mění) nikdy nenastaví neplatný/prázdný výběr.
// Roletka už musí být naplněná (addItems) — jinak není podle čeho ořezávat.
inline int clampedComboSetting(const QComboBox *combo, const QString &key, int defaultIndex) {
    const int stored = QSettings().value(key, defaultIndex).toInt();
    return std::clamp(stored, 0, combo->count() - 1);
}
