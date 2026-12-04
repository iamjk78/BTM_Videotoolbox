#pragma once

#include <QPushButton>

class QScrollArea;

// Plovoucí tlačítko "nahoru" ukotvené v pravém dolním rohu `host` (celá
// stránka nástroje) — objeví se, jen když je `scrollArea` posunutá dolů.
// Samostatná komponenta, ať se vzor (repozice při resize, napojení na
// scrollbar) nekopíruje do každé stránky s QScrollArea zvlášť — každá
// nová i budoucí stránka s dlouhým obsahem tohle jen vytvoří, nic dalšího
// nemusí implementovat.
class ScrollToTopButton : public QPushButton {
    Q_OBJECT

public:
    explicit ScrollToTopButton(QWidget *host, QScrollArea *scrollArea);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void reposition();

    QWidget *m_host;
};
