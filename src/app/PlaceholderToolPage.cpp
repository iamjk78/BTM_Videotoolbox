#include "PlaceholderToolPage.hpp"
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>

PlaceholderToolPage::PlaceholderToolPage(const QString &toolTitle, QWidget *parent)
    : QWidget(parent)
{
    auto layout = new QVBoxLayout(this);

    auto backBtn = new QPushButton("← Zpět", this);
    connect(backBtn, &QPushButton::clicked, this, &PlaceholderToolPage::backRequested);
    layout->addWidget(backBtn, 0, Qt::AlignLeft);

    layout->addStretch();
    auto label = new QLabel("Tady bude: " + toolTitle, this);
    label->setAlignment(Qt::AlignCenter);
    label->setStyleSheet("font-size: 18px; color: #888888;");
    layout->addWidget(label);
    layout->addStretch();
}
