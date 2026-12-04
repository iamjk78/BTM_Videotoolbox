#pragma once

#include <QFrame>

class QHBoxLayout;

// Klikatelná dlaždice nástroje pro hlavní nabídku (launcher). Neaktivní
// karty (available == false) jsou vizuálně ztlumené a nevydávají clicked().
// Písmeno v levém horním rohu odpovídá klávesové zkratce (viz LauncherWidget).
class ToolCardWidget : public QFrame {
    Q_OBJECT

public:
    ToolCardWidget(const QString &shortcutLabel, const QString &emoji,
                   const QString &title, const QString &subtitle,
                   bool available, QWidget *parent = nullptr);

    // Nahradí výchozí emoji "plaketu" vlastním widgetem (např. animací).
    // Volající předává vlastnictví.
    void setIconWidget(QWidget *widget);

signals:
    void clicked();

protected:
    void mousePressEvent(QMouseEvent *event) override;

private:
    bool m_available;
    QHBoxLayout *m_iconRow = nullptr;
    QWidget *m_iconWidget = nullptr;
};
