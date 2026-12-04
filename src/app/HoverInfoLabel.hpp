#pragma once

#include <QLabel>

// QLabel s vlastním plovoucím popiskem místo nativního QToolTip — Qt
// tooltip spolehlivě nejde donutit k požadované šířce (vyzkoušeno přes
// CSS i ruční zalomení, beze změny), takže místo setToolTip() se
// používá setHoverInfo() a popisek se vykresluje jako vlastní malé okno
// s pevnou šířkou a zalomením textu.
class HoverInfoLabel : public QLabel {
    Q_OBJECT

public:
    explicit HoverInfoLabel(const QString &text = QString(), QWidget *parent = nullptr);

    void setHoverInfo(const QString &text);

protected:
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_hoverInfo;
    QLabel *m_popup = nullptr;
};
