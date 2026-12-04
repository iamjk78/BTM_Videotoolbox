#pragma once

#include <QWidget>

class SimpleSlider : public QWidget {
    Q_OBJECT

public:
    explicit SimpleSlider(QWidget *parent = nullptr);

    void setRange(int min, int max);
    void setValue(int value);
    int value() const { return m_value; }

    void setInfoText(const QString &text) { m_infoText = text; update(); }
    void setMinimumHeight(int h) { QWidget::setMinimumHeight(h); }

signals:
    void sliderMoved(int value);
    void valueChanged(int value);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;

private:
    int positionFromMouse(int mouseX);

    int m_min = 0;
    int m_max = 100;
    int m_value = 0;
    bool m_dragging = false;
    QString m_infoText = "";  // Text zobrazovaný v slideru
};
