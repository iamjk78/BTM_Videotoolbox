#include "FileHistoryDialog.hpp"
#include "FileHistory.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QLineEdit>
#include <QPushButton>
#include <QFileInfo>
#include <QDir>
#include <QDesktopServices>
#include <QUrl>
#include <QProcess>
#include <QMessageBox>
#include <QSettings>

namespace {
constexpr const char *kSettingsColumnWidthsKey = "fileHistory/columnWidths";
}

FileHistoryDialog::FileHistoryDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Historie vytvořených souborů");
    resize(640, 420);

    auto layout = new QVBoxLayout(this);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText("Hledat podle názvu, nástroje nebo data…");
    connect(m_filterEdit, &QLineEdit::textChanged, this, &FileHistoryDialog::onFilterChanged);
    layout->addWidget(m_filterEdit);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({"Soubor", "Nástroj", "Vytvořeno"});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSortingEnabled(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &FileHistoryDialog::onOpenSelected);
    layout->addWidget(m_table);

    const QByteArray columnState = QSettings().value(kSettingsColumnWidthsKey).toByteArray();
    if (!columnState.isEmpty()) {
        m_table->horizontalHeader()->restoreState(columnState);
    }
    connect(m_table->horizontalHeader(), &QHeaderView::sectionResized, this, [this] {
        QSettings().setValue(kSettingsColumnWidthsKey, m_table->horizontalHeader()->saveState());
    });

    auto btnRow = new QHBoxLayout();
    auto openBtn = new QPushButton("Otevřít ve Finderu/Průzkumníku", this);
    connect(openBtn, &QPushButton::clicked, this, &FileHistoryDialog::onOpenSelected);
    btnRow->addWidget(openBtn);

    m_clearBtn = new QPushButton("🗑 Odstranit historii", this);
    connect(m_clearBtn, &QPushButton::clicked, this, &FileHistoryDialog::onClearHistory);
    btnRow->addWidget(m_clearBtn);

    btnRow->addStretch();
    auto closeBtn = new QPushButton("Zavřít", this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);

    reloadData();
    updateClearButtonState();
}

void FileHistoryDialog::showEvent(QShowEvent *event) {
    QDialog::showEvent(event);
    reloadData();
    updateClearButtonState();
    onFilterChanged();  // zachovat aktivní filtr i po načtení nových dat
}

void FileHistoryDialog::updateClearButtonState() {
    m_clearBtn->setEnabled(m_table->rowCount() > 0);
}

void FileHistoryDialog::reloadData() {
    const auto entries = FileHistory::loadAll();
    m_table->setSortingEnabled(false);
    m_table->setRowCount(static_cast<int>(entries.size()));
    for (int row = 0; row < static_cast<int>(entries.size()); ++row) {
        const auto &entry = entries[static_cast<size_t>(row)];
        m_table->setItem(row, 0, new QTableWidgetItem(QFileInfo(entry.filePath).fileName()));
        m_table->setItem(row, 1, new QTableWidgetItem(entry.toolName));
        auto dateItem = new QTableWidgetItem(entry.createdAt.toString("yyyy-MM-dd HH:mm"));
        dateItem->setData(Qt::UserRole, entry.createdAt);
        m_table->setItem(row, 2, dateItem);
        m_table->item(row, 0)->setData(Qt::UserRole, entry.filePath);
    }
    m_table->setSortingEnabled(true);
    // Výchozí řazení — nejnovější nahoře. Uživatel může kliknout na
    // záhlaví kterékoli sloupce a řadit jinak, tohle je jen výchozí stav
    // při každém otevření/obnovení dialogu.
    m_table->sortByColumn(2, Qt::DescendingOrder);
}

void FileHistoryDialog::onFilterChanged() {
    const QString filter = m_filterEdit->text().trimmed().toLower();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        bool match = filter.isEmpty();
        if (!match) {
            for (int col = 0; col < m_table->columnCount(); ++col) {
                if (m_table->item(row, col)->text().toLower().contains(filter)) {
                    match = true;
                    break;
                }
            }
        }
        m_table->setRowHidden(row, !match);
    }
}

void FileHistoryDialog::onClearHistory() {
    const int count = m_table->rowCount();
    if (count == 0) {
        return;
    }
    // Nevratná akce — vždy se ptát. Text výslovně uklidňuje, že samotné
    // vytvořené soubory na disku zůstanou (maže se jen evidence v appce).
    const auto answer = QMessageBox::question(this, "Odstranit historii",
        QString("Opravdu smazat celou historii (%1 záznamů)?\n\n"
                "Smaže se jen evidence v aplikaci — samotné vytvořené "
                "soubory na disku zůstanou nedotčené.").arg(count),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    FileHistory::clear();
    reloadData();
    updateClearButtonState();
}

void FileHistoryDialog::onOpenSelected() {
    const int row = m_table->currentRow();
    if (row < 0) {
        return;
    }
    const QString path = m_table->item(row, 0)->data(Qt::UserRole).toString();
#if defined(Q_OS_MAC)
    QProcess::startDetached("open", {"-R", path});
#elif defined(Q_OS_WIN)
    QProcess::startDetached("explorer.exe", {"/select," + QDir::toNativeSeparators(path)});
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}
