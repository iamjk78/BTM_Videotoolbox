#include "SimpleSlider.hpp"
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPainter>

SimpleSlider::SimpleSlider(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(20);
    setFocusPolicy(Qt::StrongFocus);
}

void SimpleSlider::setRange(int min, int max) {
    m_min = min;
    m_max = max;
    if (m_value > m_max) m_value = m_max;
    if (m_value < m_min) m_value = m_min;
}

void SimpleSlider::setValue(int value) {
    int newValue = qBound(m_min, value, m_max);
    if (newValue != m_value) {
        m_value = newValue;
        emit valueChanged(m_value);
        update();
    } else {
    }
}

int SimpleSlider::positionFromMouse(int mouseX) {
    if (width() <= 0 || m_max == m_min) return m_min;
    // Použij double aritmetiku pro přesnější výpočet
    double ratio = static_cast<double>(mouseX) / width();
    double value = m_min + (m_max - m_min) * ratio;
    return static_cast<int>(value + 0.5);  // Správné zaokrouhlení
}

void SimpleSlider::mousePressEvent(QMouseEvent *event) {
    m_dragging = true;
    int newPos = positionFromMouse(static_cast<int>(event->position().x()));
    setValue(newPos);
    emit sliderMoved(m_value);
    setFocus();
}

void SimpleSlider::mouseMoveEvent(QMouseEvent *event) {
    if (m_dragging) {
        setValue(positionFromMouse(static_cast<int>(event->position().x())));
        emit sliderMoved(m_value);
    }
}

void SimpleSlider::mouseReleaseEvent(QMouseEvent *event) {
    Q_UNUSED(event);
    m_dragging = false;
}

void SimpleSlider::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Down) {
        setValue(m_value - 1);
        emit sliderMoved(m_value);
        event->accept();
    } else if (event->key() == Qt::Key_Right || event->key() == Qt::Key_Up) {
        setValue(m_value + 1);
        emit sliderMoved(m_value);
        event->accept();
    } else if (event->key() == Qt::Key_PageUp) {
        setValue(m_value - (m_max - m_min) / 20);
        emit sliderMoved(m_value);
        event->accept();
    } else if (event->key() == Qt::Key_PageDown) {
        setValue(m_value + (m_max - m_min) / 20);
        emit sliderMoved(m_value);
        event->accept();
    } else {
        QWidget::keyPressEvent(event);
    }
}

void SimpleSlider::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter p(this);

    // Pozadí
    p.fillRect(rect(), QColor(240, 240, 240));

    // Horní část (již přehraná)
    if (m_value > m_min && m_max > m_min) {
        int filledWidth = (m_value - m_min) * width() / (m_max - m_min);
        p.fillRect(0, 0, filledWidth, height(), QColor(52, 152, 219));
    }

    // Posuvník (handle)
    int handleX = 0;
    if (m_max > m_min && width() > 0) {
        handleX = (m_value - m_min) * width() / (m_max - m_min);
    }
    p.fillRect(handleX - 3, 0, 6, height(), QColor(0, 0, 0));

    // Ohraničení
    p.drawRect(0, 0, width() - 1, height() - 1);

    // Text v slideru (uprostřed) — stejný font jako ostatní UI
    if (!m_infoText.isEmpty()) {
        p.setFont(this->font());  // Použij font z widgetu (stejný jako metadata panel)
        p.setPen(QColor(0, 0, 0));
        QRect textRect = rect().adjusted(5, 0, -5, 0);
        p.drawText(textRect, Qt::AlignCenter, m_infoText);
    }
}

void SimpleSlider::focusInEvent(QFocusEvent *event) {
    QWidget::focusInEvent(event);
    update();
}
