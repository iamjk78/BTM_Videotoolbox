#include "VideoOpenWorker.hpp"

void VideoOpenWorker::open(const QString &filePath, bool analyzeExtendedInfo) {
    // Jen čtecí/demux operace (soubor, metadata) — žádný HW dekodér se tu
    // nevytváří, takže tohle vlákno na macOS nepotřebuje autorelease pool
    // (na rozdíl od dřívější verze, viz komentář v .hpp).
    try {
        auto ffmpeg = std::make_shared<FFmpegWrapper>();
        // Příznak drží shared_ptr, který žije stejně dlouho jako worker —
        // ukazatel předaný FFmpegu tedy po celou dobu otevírání platí.
        ffmpeg->setAbortFlag(m_abort.get());
        ffmpeg->openFile(filePath.toStdString());
        const VideoMetadata metadata = ffmpeg->getMetadata(analyzeExtendedInfo);

        if (m_abort->load()) {
            // Mezitím se začalo otevírat jiné video — výsledek by stejně
            // zahodila kontrola generace, tak ať se ani neposílá.
            emit failed("Otevírání videa bylo přerušeno.");
            return;
        }

        // Příznak smí přerušovat jen otevírání. Wrapper se pak používá na GUI
        // vlákně k přehrávání a příznak (vlastní worker/widget) může zaniknout
        // či být nastaven na true při otevírání dalšího videa. Zde wrapper
        // ještě vlastní jen tohle vlákno, takže vynulování nemá souběh.
        ffmpeg->setAbortFlag(nullptr);
        emit opened(ffmpeg, metadata);
    } catch (const std::exception &e) {
        emit failed(QString::fromStdString(e.what()));
    } catch (...) {
        // Výjimka mimo std:: hierarchii by ze slotu na vlákně Qt propadla
        // do std::terminate() (tvrdý pád appky) — stejný vzor jako v
        // encode workerech.
        emit failed(QStringLiteral("Neočekávaná chyba při otevírání videa."));
    }
}
