#include "ImageResizeWorker.hpp"
#include "OutputWork.hpp"

#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <cstring>

namespace {

// Načte obrázek z disku a převede na RGBA buffer pro core vrstvu.
// Prázdný (neplatný) výsledek = soubor se nepodařilo přečíst.
//
// EXIF orientace se záměrně NEaplikuje (setAutoTransform(false)) — appka
// obrázek needituje podle EXIF, viz ImageDropWidget::openImage() a task #16;
// referenční skript BTM_VideoRobotu se chová stejně.
FrameConverter::RgbaImage loadRgbaFromDisk(const QString &path) {
    FrameConverter::RgbaImage out;

    QImageReader reader(path);
    reader.setAutoTransform(false);
    const QImage img = reader.read();
    if (img.isNull()) {
        return out;
    }

    const QImage rgba = img.convertToFormat(QImage::Format_RGBA8888);
    out.width = rgba.width();
    out.height = rgba.height();
    out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
    // Po řádcích, ne jedním blokem — QImage smí mít řádky zarovnané
    // (bytesPerLine > width*4), stejný vzor jako v ImageToVideoPage.
    for (int y = 0; y < out.height; ++y) {
        std::memcpy(out.pixels.data() + static_cast<size_t>(y) * out.width * 4,
                    rgba.constScanLine(y), static_cast<size_t>(out.width) * 4);
    }
    return out;
}

}  // namespace

ImageResizeWorker::ImageResizeWorker(QObject *parent) : QObject(parent) {}

void ImageResizeWorker::cancel() {
    {
        // Příznaky, na kterých čeká waitIfPaused() přes condition_variable,
        // musí být měněné pod stejným mutexem — jinak hrozí ztracená
        // notifikace (worker se zablokuje těsně po vyhodnocení predikátu,
        // ještě než je zaregistrovaný jako čekající, a notify se ztratí).
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_cancelled = true;
        m_paused = false;  // kdyby čekal na pauzu, probrat ho
    }
    m_pauseCv.notify_all();
}

void ImageResizeWorker::togglePause() {
    bool nowPaused;
    {
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_paused = !m_paused.load();
        nowPaused = m_paused.load();
    }
    m_pauseCv.notify_all();
    emit paused(nowPaused);
}

void ImageResizeWorker::run(std::vector<Job> jobs) {
    const int jobCount = static_cast<int>(jobs.size());

    for (int jobIndex = 0; jobIndex < jobCount; ++jobIndex) {
        if (m_cancelled) {
            break;
        }
        const Job &job = jobs[static_cast<size_t>(jobIndex)];

        // Zmenšení jednoho obrázku je téměř okamžité (žádná smyčka přes
        // snímky jako u videa) — pauza tak reálně vyjde na střih mezi
        // úkoly, ne uprostřed jednoho.
        {
            std::unique_lock<std::mutex> lock(m_pauseMutex);
            m_pauseCv.wait(lock, [this]() { return !m_paused || m_cancelled.load(); });
        }
        if (m_cancelled) {
            break;
        }

        QElapsedTimer timer;
        timer.start();
        emit progressChanged(0, 0, jobIndex + 1, jobCount);

        const QString workPath = OutputWork::workPath(job.outputPath);
        std::string error;
        // Poslední záchrana proti výjimce z jádra: propagovaná ze slotu na
        // vlákně Qt by skončila std::terminate(), tedy tvrdým pádem appky
        // i se zbytkem fronty. Radši ji převedeme na běžnou chybu úkolu.
        try {
            // Načtení až tady, ne při sestavení úkolu — v paměti je vždy
            // nejvýš jeden obrázek, ať je ve frontě kolik chce položek.
            const FrameConverter::RgbaImage image = loadRgbaFromDisk(job.sourcePath);
            if (!image.isValid()) {
                error = "Nepodařilo se načíst zdrojový obrázek (soubor mezitím "
                        "zmizel, nebo je poškozený).";
            } else {
                error = ImageResizeEncoder::encode(
                    image, job.settings, workPath.toStdString());
            }

            // Ověření integrity výstupu (#22 vzor) na worker vlákně.
            // Poškozený soubor rovnou smažeme.
            if (error.empty()) {
                error = ImageResizeEncoder::verify(
                    workPath.toStdString(), job.expectedWidth, job.expectedHeight);
                if (!error.empty()) {
                    QFile::remove(workPath);
                }
            }
        } catch (const std::exception &e) {
            error = std::string("Neočekávaná chyba při zpracování: ") + e.what();
            QFile::remove(workPath);
        } catch (...) {
            // Výjimka mimo std:: hierarchii by jinak propadla ze slotu na
            // vlákně Qt až do std::terminate() (tvrdý pád i se zbytkem fronty).
            error = "Neočekávaná chyba při zpracování.";
            QFile::remove(workPath);
        }

        emit progressChanged(100, 0, jobIndex + 1, jobCount);
        if (error.empty() && !OutputWork::commit(workPath, job.outputPath)) {
            error = "Nepodařilo se uložit výsledný soubor na cílové místo.";
        }
        if (!error.empty()) {
            QFile::remove(workPath);
        }
        emit jobFinished(jobIndex, job.outputPath, QString::fromStdString(error));
    }

    emit allFinished();
}
