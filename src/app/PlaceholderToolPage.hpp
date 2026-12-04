#pragma once

#include <QWidget>

// Dočasná stránka nástroje, dokud není implementovaná skutečná funkce.
// Ověřuje navigaci launcher → stránka → zpět.
class PlaceholderToolPage : public QWidget {
    Q_OBJECT

public:
    explicit PlaceholderToolPage(const QString &toolTitle, QWidget *parent = nullptr);

signals:
    void backRequested();
};
