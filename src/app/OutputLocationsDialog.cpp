#include "OutputLocationsDialog.hpp"
#include "OutputLocations.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QLabel>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QLineEdit>
#include <QDir>

OutputLocationsDialog::OutputLocationsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Spravovat vlastní umístění");
    resize(480, 360);

    auto layout = new QVBoxLayout(this);

    auto infoLabel = new QLabel(
        "Vestavěné umístění (složka Downloads) tady není — "
        "spravovat lze jen vlastní přidané složky.", this);
    infoLabel->setWordWrap(true);
    layout->addWidget(infoLabel);

    m_list = new QListWidget(this);
    connect(m_list, &QListWidget::itemSelectionChanged, this, &OutputLocationsDialog::updateRemoveButtonState);
    layout->addWidget(m_list);

    auto btnRow = new QHBoxLayout();
    auto addBtn = new QPushButton("+ Přidat vlastní složku", this);
    connect(addBtn, &QPushButton::clicked, this, &OutputLocationsDialog::onAddLocation);
    btnRow->addWidget(addBtn);

    m_removeBtn = new QPushButton("🗑 Odebrat vybranou", this);
    connect(m_removeBtn, &QPushButton::clicked, this, &OutputLocationsDialog::onRemoveSelected);
    btnRow->addWidget(m_removeBtn);

    btnRow->addStretch();
    auto closeBtn = new QPushButton("Zavřít", this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);

    reloadList();
    updateRemoveButtonState();
}

void OutputLocationsDialog::reloadList() {
    m_list->clear();
    for (const auto &loc : OutputLocations::all()) {
        if (!loc.removable) {
            continue;
        }
        auto item = new QListWidgetItem(QString("%1 — %2").arg(loc.label, loc.path));
        item->setData(Qt::UserRole, loc.id);
        m_list->addItem(item);
    }
}

void OutputLocationsDialog::updateRemoveButtonState() {
    m_removeBtn->setEnabled(m_list->currentItem() != nullptr);
}

void OutputLocationsDialog::onAddLocation() {
    const QString dir = QFileDialog::getExistingDirectory(this, "Vyberte cílovou složku",
        QDir::homePath());
    if (dir.isEmpty()) {
        return;
    }

    bool ok = false;
    const QString label = QInputDialog::getText(this, "Název umístění",
        "Zobrazovaný název v roletce:", QLineEdit::Normal, QDir(dir).dirName(), &ok).trimmed();
    if (!ok || label.isEmpty()) {
        return;
    }

    OutputLocations::addCustom(label, dir);
    reloadList();
}

void OutputLocationsDialog::onRemoveSelected() {
    QListWidgetItem *item = m_list->currentItem();
    if (!item) {
        return;
    }
    const auto answer = QMessageBox::question(this, "Odebrat umístění",
        QString("Odebrat umístění \"%1\" ze seznamu?\n\n"
                "Odebere se jen z nabídky appky — samotná složka na disku "
                "zůstane nedotčená.").arg(item->text()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    OutputLocations::removeCustom(item->data(Qt::UserRole).toString());
    reloadList();
    updateRemoveButtonState();
}
