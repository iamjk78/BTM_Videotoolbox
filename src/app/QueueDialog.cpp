#include "QueueDialog.hpp"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QIcon>
#include <QPixmap>
#include <QKeyEvent>
#include <QEvent>

QueueDialog::QueueDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Fronta ke zpracování");
    setModal(false);
    resize(420, 320);

    auto layout = new QVBoxLayout(this);

    m_list = new QListWidget(this);
    m_list->setIconSize(QSize(64, 64));
    layout->addWidget(m_list);

    auto buttonsLayout = new QHBoxLayout();
    m_removeBtn = new QPushButton("🗑 Odebrat vybrané", this);
    m_clearAllBtn = new QPushButton("🗑️ Odstranit celou frontu", this);
    buttonsLayout->addWidget(m_removeBtn);
    buttonsLayout->addWidget(m_clearAllBtn);
    buttonsLayout->addStretch();
    layout->addLayout(buttonsLayout);

    connect(m_removeBtn, &QPushButton::clicked, this, [this]() {
        const int row = m_list->currentRow();
        if (row >= 0) {
            emit removeRequested(row);
        }
    });
    connect(m_clearAllBtn, &QPushButton::clicked, this, [this]() {
        emit clearAllRequested();
    });
}

void QueueDialog::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QDialog::keyPressEvent(event);
}

void QueueDialog::changeEvent(QEvent *event) {
    QDialog::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && !isActiveWindow()) {
        close();
    }
}

void QueueDialog::setItems(const std::vector<Item> &items) {
    m_list->clear();
    for (const Item &item : items) {
        auto listItem = new QListWidgetItem(QIcon(QPixmap::fromImage(item.thumbnail)), item.summary);
        m_list->addItem(listItem);
    }
}
