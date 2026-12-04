#pragma once

#include <QDialog>
#include <QLabel>
#include <QTimer>
#include <QPixmap>
#include <vector>

class ZoomDialog : public QDialog {
    Q_OBJECT

public:
    explicit ZoomDialog(const std::vector<uint8_t> &jpegGray,
                       const std::vector<uint8_t> &jpegRed,
                       const QString &title,
                       QWidget *parent = nullptr);
    ~ZoomDialog();

private slots:
    void onBlinkTimer();

private:
    QLabel *m_imageLabel = nullptr;

    QTimer *m_blinkTimer = nullptr;
    bool m_showRed = true;
    QPixmap m_imageGray;   // Diff pixely šedě
    QPixmap m_imageRed;    // Diff pixely červeně
};
