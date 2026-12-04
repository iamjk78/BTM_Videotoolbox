#pragma once

#include <QDialog>
#include <QImage>

class QLabel;

// Zvětšené zobrazení jednoho (aktuálně přehrávaného) frame — bez blikání,
// na rozdíl od ZoomDialog, který ukazuje diff mezi dvěma videi.
class FrameZoomDialog : public QDialog {
    Q_OBJECT

public:
    explicit FrameZoomDialog(const QImage &image, const QString &title,
                             QWidget *parent = nullptr);

private:
    QLabel *m_imageLabel = nullptr;
};
