#pragma once

#include <QImage>
#include <QSize>
#include <QString>
#include <QThread>
#include <atomic>

// Náhled videa při najetí myší na miniaturu: na vlákně na pozadí dekóduje
// video v reálném čase (HW dekódování, zmenšení na velikost miniatury) a
// posílá snímky signálem frameReady(). Přehraje video jednou; pak vlákno
// skončí (finished()). stop() ho přeruší, aniž by blokovalo.
class VideoHoverPreview : public QThread {
    Q_OBJECT

public:
    VideoHoverPreview(const QString &path, QSize frameSize, QObject *parent = nullptr);

    void stop() { m_stop = true; }

signals:
    void frameReady(const QImage &frame);

protected:
    void run() override;

private:
    QString m_path;
    QSize m_size;
    std::atomic<bool> m_stop{false};
};
