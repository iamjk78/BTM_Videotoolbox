#include "VideoPlayerWidget.hpp"
#include "VideoOpenWorker.hpp"
#include <QTimer>
#include <QThread>
#include <QLabel>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QResizeEvent>
#include <QMouseEvent>
#include <QFileInfo>
#include <QUrl>
#include <QImage>
#include <algorithm>
#include <array>

extern "C" {
#include <libavutil/frame.h>
}

namespace {
// Fullscreen quad: pos(x,y) + tex(u,v). Textura je vertikálně flipnutá
// (video má počátek vlevo nahoře, GL vlevo dole), proto v = 1 - v.
constexpr float kQuad[] = {
    // pos      // tex
    -1.f, -1.f,  0.f, 1.f,
     1.f, -1.f,  1.f, 1.f,
    -1.f,  1.f,  0.f, 0.f,
     1.f,  1.f,  1.f, 0.f,
};

// uRotation: 0 = beze změny, 1 = 90° doprava (CW), 2 = 180°, 3 = -90°
// doleva (CCW) — stejná konvence směru jako CPU rotateRgbaForPreview()
// níž (viz i core/VideoEncoderCommon.cpp::rotateYuv420pInto, se kterou to
// musí vizuálně souhlasit). Otočení textury tady nahrazuje CPU rotaci
// dřívějšího přehrávání (viz uploadTextureIfNeeded) — otáčí se JEN náhled
// při přehrávání, žádný export/kódování se týhle změny nedotýká.
const char *kVertexShader = R"(
#version 150 core
in vec2 aPos;
in vec2 aTex;
uniform vec2 uScale;
uniform int uRotation;
out vec2 vTex;
void main() {
    gl_Position = vec4(aPos * uScale, 0.0, 1.0);
    vec2 t = aTex - vec2(0.5, 0.5);
    vec2 r;
    if (uRotation == 1) {
        r = vec2(t.y, -t.x);
    } else if (uRotation == 2) {
        r = vec2(-t.x, -t.y);
    } else if (uRotation == 3) {
        r = vec2(-t.y, t.x);
    } else {
        r = t;
    }
    vTex = r + vec2(0.5, 0.5);
}
)";

const char *kFragmentShader = R"(
#version 150 core
in vec2 vTex;
out vec4 fragColor;
uniform sampler2D uTexture;
void main() {
    fragColor = texture(uTexture, vTex);
}
)";
// Otočí RGBA buffer o násobek 90° — čistě pro náhled (viz
// setPreviewRotationDegrees), stejná pixel-mapovací konvence jako
// core/VideoToH26xEncoder.cpp::rotateYuv420pInto, ať náhled odpovídá tomu,
// co doopravdy vyrobí kódování.
FrameConverter::RgbaImage rotateRgbaForPreview(const FrameConverter::RgbaImage &src, int degrees) {
    if (degrees == 0 || !src.isValid()) {
        return src;
    }
    const int srcW = src.width;
    const int srcH = src.height;
    const bool swapDims = (degrees == 90 || degrees == -90);

    FrameConverter::RgbaImage dst;
    dst.width = swapDims ? srcH : srcW;
    dst.height = swapDims ? srcW : srcH;
    dst.pixels.resize(static_cast<size_t>(dst.width) * dst.height * 4);

    for (int y = 0; y < srcH; ++y) {
        for (int x = 0; x < srcW; ++x) {
            int dx, dy;
            if (degrees == 180) {
                dx = srcW - 1 - x;
                dy = srcH - 1 - y;
            } else if (degrees == 90) {  // Doprava (clockwise)
                dy = x;
                dx = srcH - 1 - y;
            } else {  // -90, Doleva (counter-clockwise)
                dy = srcW - 1 - x;
                dx = y;
            }
            const uint8_t *sp = &src.pixels[(static_cast<size_t>(y) * srcW + x) * 4];
            uint8_t *dp = &dst.pixels[(static_cast<size_t>(dy) * dst.width + dx) * 4];
            dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
        }
    }
    return dst;
}

}  // namespace

bool VideoPlayerWidget::isVideoFile(const QString &path) {
    static const QStringList exts = {"mp4", "mkv", "avi", "webm", "mov", "m4v", "mpg", "mpeg", "wmv", "flv"};
    return exts.contains(QFileInfo(path).suffix().toLower());
}

VideoPlayerWidget::VideoPlayerWidget(QWidget *parent)
    : QOpenGLWidget(parent)
{
    // Registrace typů použitých ve VideoOpenWorker::opened signálu — ten
    // se doručuje přes hranici vlákna (queued spojení), Qt proto musí
    // umět tyhle typy zkopírovat/zahodit ve vnitřní frontě událostí.
    // Volání je idempotentní (bezpečné volat víckrát, i z víc instancí
    // VideoPlayerWidget).
    qRegisterMetaType<std::shared_ptr<FFmpegWrapper>>("std::shared_ptr<FFmpegWrapper>");
    qRegisterMetaType<VideoMetadata>("VideoMetadata");

    // Pevná velikost v poměru 16:9 — neroste ani nesmršťuje se s oknem
    // appky (stejná hodnota jako ImageDropWidget::ImageDropWidget, ať mají
    // náhled videa a náhled obrázku vždy stejný tvar i velikost).
    setFixedSize(400, 225);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAcceptDrops(true);

    m_playbackTimer = new QTimer(this);
    connect(m_playbackTimer, &QTimer::timeout, this, &VideoPlayerWidget::onPlaybackTick);

    // Overlay nápověda (prázdný stav / drag&drop) přes GL plochu.
    m_overlayLabel = new QLabel(this);
    m_overlayLabel->setAlignment(Qt::AlignCenter);
    m_overlayLabel->setWordWrap(true);
    // Bez tohohle by label (jako widget nahoře v z-order) sám spolykal
    // kliknutí na plochu bez videa a mousePressEvent() níž by se vůbec
    // nezavolal — proto klik na "Přetáhni sem video" nikdy neotevřel
    // dialog pro výběr souboru.
    m_overlayLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    updateOverlay();
}

VideoPlayerWidget::~VideoPlayerWidget() {
    // Nenechat otevírání na pozadí přežít widget, jehož signály stejně
    // po zániku "this" už nikdo nezpracuje (connect() níž má "this" jako
    // kontext, takže by se to samo bezpečně odpojilo — ale ať vlákno
    // zbytečně neběží dál, ukončíme ho tady).
    stopOpenThread();

    makeCurrent();
    if (m_texture != 0) {
        glDeleteTextures(1, &m_texture);
    }
    m_vbo.destroy();
    m_vao.destroy();
    doneCurrent();
}

void VideoPlayerWidget::openVideo(const std::string &filePath) {
    pause();
    emit videoOpening();  // Signalizuj že se video začíná otevírat

    // Jen otevření souboru + metadata (demux, žádné dekódování) běží na
    // pozadí (VideoOpenWorker) — appka díky tomu zůstává použitelná (jde
    // hned kliknout na otevření dalšího videa, třeba do druhého přehrávače
    // u Porovnání videí) i u velkých/síťových souborů. m_openGeneration
    // chrání proti tomu, aby výsledek dřívějšího (ještě běžícího)
    // otevírání přepsal už novější otevřené video, pokud uživatel stihl
    // kliknout na otevření znovu dřív, než to předchozí doběhlo.
    //
    // FrameDecoder (HW dekodér — VideoToolbox/CUDA/QSV) se záměrně
    // vytváří a inicializuje až tady, na GUI vlákně (viz opened() níž),
    // NE na pozadí: HW dekódovací session vytvořená na krátkodobém
    // worker vlákně, které se hned po dokončení ukončí, zůstává použitelná
    // i z jiného vlákna, ale reálně naměřeno výrazně pomalejší dekódování
    // (~150 ms/snímek místo jednotek ms) po celou dobu přehrávání —
    // odladěno srovnáním s Video Comparatorem, kde se HW dekodér vždy
    // inicializuje synchronně na GUI vlákně a zůstává tam po celou dobu
    // přehrávání.
    ++m_openGeneration;
    const int generation = m_openGeneration;

    stopOpenThread();

    m_openThread = new QThread(this);
    auto worker = new VideoOpenWorker();
    m_openAbort = worker->abortFlag();
    worker->moveToThread(m_openThread);
    const bool analyzeExtendedInfo = m_analyzeExtendedInfo;

    connect(m_openThread, &QThread::started, worker, [worker, filePath, analyzeExtendedInfo]() {
        worker->open(QString::fromStdString(filePath), analyzeExtendedInfo);
    });

    connect(worker, &VideoOpenWorker::opened, this,
        [this, generation](std::shared_ptr<FFmpegWrapper> ffmpeg, VideoMetadata metadata) {
            if (generation != m_openGeneration) {
                return;  // appka mezitím začala otevírat jiné video
            }
            m_ffmpeg = ffmpeg;
            m_metadata = metadata;

            try {
                m_decoder = std::make_shared<FrameDecoder>(*m_ffmpeg);
                m_decoder->init();
            } catch (const std::exception &e) {
                m_decoder.reset();
                m_ffmpeg.reset();
                updateOverlay();
                emit errorOccurred(QString::fromStdString(e.what()));
                return;
            }

            m_currentPtsMs = 0;
            m_reachedEnd = false;
            AVFrame *frame = av_frame_alloc();
            if (frame) {
                if (m_decoder->decodeNextFrame(frame)) {
                    m_currentFrame = m_converter.toRgba(frame);
                    m_frameDirty = true;
                    const int64_t ptsMs = m_ffmpeg->ptsToMs(frame->pts);
                    if (ptsMs >= 0) {
                        m_currentPtsMs = ptsMs;
                    }
                }
                av_frame_free(&frame);
            }

            // Neobvyklý kodek — appka pořád video přehraje, jen na to
            // upozorní (#25) — může dělat problémy v CMS/mediaplayerech.
            static const std::array<const char *, 4> kKnownGoodCodecs = {
                "h264", "hevc", "vp9", "mpeg4"
            };
            const bool isKnownCodec = std::any_of(kKnownGoodCodecs.begin(), kKnownGoodCodecs.end(),
                [this](const char *codec) { return m_metadata.videoCodec == codec; });
            if (!isKnownCodec) {
                emit unusualCodecWarning(QString::fromStdString(m_metadata.videoCodec));
            }

            emit metadataLoaded(m_metadata);
            emit videoOpened();
            updateOverlay();
            update();
        });

    connect(worker, &VideoOpenWorker::failed, this,
        [this, generation](const QString &error) {
            if (generation != m_openGeneration) {
                return;
            }
            updateOverlay();
            emit errorOccurred(error);
        });

    connect(worker, &VideoOpenWorker::opened, m_openThread, &QThread::quit);
    connect(worker, &VideoOpenWorker::failed, m_openThread, &QThread::quit);
    connect(m_openThread, &QThread::finished, worker, &QObject::deleteLater);
    // Teprve tady je vlákno na pozadí doopravdy pryč (na rozdíl od
    // opened/failed výš, které přijdou dřív, než quit() stihne dovést
    // vlákno ke skutečnému konci) — viz komentář u signálu v .hpp.
    connect(m_openThread, &QThread::finished, this, [this, generation]() {
        if (generation == m_openGeneration) {
            emit backgroundWorkFinished();
        }
    });

    m_openThread->start();
}

void VideoPlayerWidget::stopOpenThread() {
    if (!m_openThread) {
        return;
    }

    // Nejdřív požádat o přerušení, teprve pak čekat — quit() sám o sobě jen
    // ukončí smyčku událostí vlákna, běžící open() nepřeruší, takže by se
    // čekalo na dokončení celého otevírání souboru (u síťového souboru
    // nebo rozšířené analýzy klidně sekundy) a GUI by po tu dobu stálo.
    if (m_openAbort) {
        m_openAbort->store(true);
    }
    m_openThread->quit();

    if (m_openThread->wait(2000)) {
        m_openThread->deleteLater();
    } else {
        // Vlákno se nezastavilo (FFmpeg uvízl v operaci, která interrupt
        // callback nekontroluje) — osamostatníme ho, ať nezanikne jako
        // potomek tohohle widgetu za běhu, a smaže se samo, až doběhne.
        m_openThread->setParent(nullptr);
        connect(m_openThread, &QThread::finished, m_openThread, &QObject::deleteLater);
    }

    m_openThread = nullptr;
    m_openAbort.reset();
}

void VideoPlayerWidget::closeVideo() {
    pause();
    m_decoder.reset();
    m_ffmpeg.reset();
    m_currentFrame = {};
    m_frameDirty = false;
    updateOverlay();
    update();
}

void VideoPlayerWidget::play() {
    if (!hasVideo() || m_isPlaying) {
        return;
    }
    // Video dohrálo do konce — druhé stisknutí "Přehrát" by jinak jen
    // spustilo časovač, který by hned napoprvé znovu zjistil konec
    // (loadNextFrame() na EOF) a playbackFinished by se vypálilo znovu,
    // aniž by se cokoli přehrálo. Přetočit na začátek (i s posuvníkem,
    // seekToMs() emituje positionChanged) předtím, než se spustí přehrávání.
    if (m_reachedEnd) {
        seekToMs(0);
    }
    m_isPlaying = true;
    double fps = m_metadata.fps > 0 ? m_metadata.fps : 25.0;
    m_playbackTimer->start(static_cast<int>(1000.0 / fps));
}

void VideoPlayerWidget::pause() {
    m_isPlaying = false;
    if (m_playbackTimer) {
        m_playbackTimer->stop();
    }
}

void VideoPlayerWidget::setPreviewRotationDegrees(int degrees) {
    if (m_previewRotationDegrees == degrees) {
        return;
    }
    m_previewRotationDegrees = degrees;
    // Otočení samo o sobě nahrání textury nevyžaduje (řeší ho shader podle
    // uRotation v paintGL), ale update() při pauznutém videu jinak nic
    // nepřekreslí — paintGL se jinak volá jen z playbackTick()/loadNextFrame().
    update();
}

QString VideoPlayerWidget::accelerationInfo() const {
    if (!m_decoder) {
        return "—";
    }
    return QString::fromStdString(m_decoder->activeAcceleration());
}

void VideoPlayerWidget::seekToMs(int64_t positionMs) {
    if (!hasVideo()) {
        return;
    }
    pause();  // Zastavit přehrávání při manual seek
    m_reachedEnd = false;

    bool movingForward = (positionMs > m_lastSeekPositionMs);
    m_lastSeekPositionMs = positionMs;

    // Seek vrací nejbližší keyframe, který může být dál od cíle
    m_ffmpeg->seekFrame(positionMs);
    m_decoder->flush();

    // Dekóduj frames dopředu, dokud se nedostaneme na požadovanou pozici
    const int maxIterations = 500;
    int iterations = 0;

    int64_t lastPtsMs = 0;
    for (iterations = 0; iterations < maxIterations; ++iterations) {
        lastPtsMs = m_currentPtsMs;
        loadNextFrame();

        if (m_currentPtsMs >= positionMs) {
            // Pokud jdeme dozadu a překročili jsme target, vrátíme se o frame zpátky
            if (!movingForward && m_currentPtsMs > positionMs && lastPtsMs > 0) {
                // Seek o frame zpátky (lineární odhad: jeden frame = ~33ms na 30fps)
                m_ffmpeg->seekFrame(lastPtsMs);
                m_decoder->flush();
                loadNextFrame();
            }
            break;
        }
    }

    update();
}

QImage VideoPlayerWidget::currentFrameImage() const {
    if (!m_currentFrame.isValid()) {
        return QImage();
    }
    // Otočit stejně jako náhled (setPreviewRotationDegrees) — zoom
    // dialog i náhled fronty tak vždy zobrazují to samé, co uživatel
    // vidí v přehrávači.
    const FrameConverter::RgbaImage rotated =
        m_previewRotationDegrees == 0 ? m_currentFrame
                                       : rotateRgbaForPreview(m_currentFrame, m_previewRotationDegrees);
    // Kopie dat (Format_RGBA8888 odpovídá tightly-packed RGBA bufferu
    // FrameConverter::RgbaImage) — .copy() zajistí nezávislost na
    // "rotated" (lokální, mizí s koncem funkce) i na dalším dekódování.
    QImage img(rotated.pixels.data(), rotated.width, rotated.height, QImage::Format_RGBA8888);
    return img.copy();
}

// ---------------------------------------------------------------------------
//  Drag & drop
// ---------------------------------------------------------------------------

void VideoPlayerWidget::dragEnterEvent(QDragEnterEvent *event) {
    if (!event->mimeData()->hasUrls()) {
        return;
    }
    // Přijmeme jen pokud je mezi dropnutými soubory aspoň jedno video.
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && isVideoFile(url.toLocalFile())) {
            event->acceptProposedAction();
            m_dragActive = true;
            updateOverlay();
            return;
        }
    }
}

void VideoPlayerWidget::dragLeaveEvent(QDragLeaveEvent *event) {
    Q_UNUSED(event);
    m_dragActive = false;
    updateOverlay();
}

void VideoPlayerWidget::dropEvent(QDropEvent *event) {
    m_dragActive = false;

    QStringList validPaths;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && isVideoFile(url.toLocalFile())) {
            validPaths << url.toLocalFile();
        }
    }
    if (validPaths.isEmpty()) {
        updateOverlay();
        return;
    }

    event->acceptProposedAction();
    openVideo(validPaths.takeFirst().toStdString());  // otevře + updateOverlay
    if (!validPaths.isEmpty()) {
        emit multipleFilesDropped(validPaths);
    }
}

void VideoPlayerWidget::resizeEvent(QResizeEvent *event) {
    QOpenGLWidget::resizeEvent(event);  // nutné pro GL (volá resizeGL)
    if (m_overlayLabel) {
        m_overlayLabel->setGeometry(rect());
    }
}

void VideoPlayerWidget::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        emit clicked();
    }
    QOpenGLWidget::mousePressEvent(event);
}

void VideoPlayerWidget::updateOverlay() {
    if (!m_overlayLabel) {
        return;
    }
    m_overlayLabel->setGeometry(rect());

    const bool showHint = !hasVideo() || m_dragActive;
    m_overlayLabel->setVisible(showHint);
    if (!showHint) {
        return;
    }

    if (m_dragActive) {
        m_overlayLabel->setText("⤵  Pusť video sem");
        m_overlayLabel->setStyleSheet(
            "QLabel { color: #ffffff; font-size: 18px; font-weight: bold;"
            " background-color: rgba(40, 110, 200, 160);"
            " border: 3px dashed #9ecbff; }");
    } else {
        m_overlayLabel->setText(m_emptyHintText);
        m_overlayLabel->setStyleSheet(
            "QLabel { color: #cccccc; font-size: 15px;"
            " background-color: rgba(0, 0, 0, 0);"
            " border: 2px dashed #555; }");
    }
    m_overlayLabel->raise();
}

void VideoPlayerWidget::onPlaybackTick() {
    loadNextFrame();
    if (!m_ffmpeg) {
        return;
    }
    // Konec videa?
    if (m_metadata.durationMs > 0 && m_currentPtsMs >= m_metadata.durationMs) {
        m_reachedEnd = true;
        pause();
        emit playbackFinished();
    }
    update();
}

void VideoPlayerWidget::loadNextFrame() {
    if (!m_decoder) {
        return;
    }

    AVFrame *frame = av_frame_alloc();
    if (!frame) {
        return;
    }

    if (m_decoder->decodeNextFrame(frame)) {
        // toRgbaInto (ne toRgba) — recykluje buffer m_currentFrame místo
        // alokace nového ~8MB pole na každý snímek; ta alokace stála
        // ~68 ms/snímek a byla hlavní příčinou trhaného přehrávání.
        m_converter.toRgbaInto(frame, m_currentFrame);
        m_frameDirty = true;

        int64_t ptsMs = m_ffmpeg->ptsToMs(frame->pts);
        if (ptsMs >= 0) {
            m_currentPtsMs = ptsMs;
        }
        emit positionChanged(m_currentPtsMs);
    } else {
        // EOF — dekodér narazil na konec proudu, i když pts ještě nemuselo
        // dosáhnout durationMs (poslední snímek u některých souborů skončí
        // pár ms před oficiální délkou) — bez tohohle by play() přetočení
        // na začátek přeskočil a jen znovu narazil na stejné EOF.
        if (m_isPlaying) {
            m_reachedEnd = true;
            pause();
            emit playbackFinished();
        }
    }

    av_frame_free(&frame);
}

void VideoPlayerWidget::initializeGL() {
    initializeOpenGLFunctions();
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);

    setupShaders();
    setupQuad();

    glGenTextures(1, &m_texture);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    m_glInitialized = true;
}

void VideoPlayerWidget::setupShaders() {
    m_program.addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexShader);
    m_program.addShaderFromSourceCode(QOpenGLShader::Fragment, kFragmentShader);
    m_program.bindAttributeLocation("aPos", 0);
    m_program.bindAttributeLocation("aTex", 1);
    m_program.link();
}

void VideoPlayerWidget::setupQuad() {
    m_vao.create();
    m_vao.bind();

    m_vbo.create();
    m_vbo.bind();
    m_vbo.allocate(kQuad, sizeof(kQuad));

    m_program.bind();
    m_program.enableAttributeArray(0);
    m_program.setAttributeBuffer(0, GL_FLOAT, 0, 2, 4 * sizeof(float));
    m_program.enableAttributeArray(1);
    m_program.setAttributeBuffer(1, GL_FLOAT, 2 * sizeof(float), 2, 4 * sizeof(float));
    m_program.release();

    m_vbo.release();
    m_vao.release();
}

void VideoPlayerWidget::uploadTextureIfNeeded() {
    if (!m_frameDirty || !m_currentFrame.isValid()) {
        return;
    }
    // Vždy nahrát přímo z m_currentFrame, beze změny — otočení dnes řeší
    // shader (viz kVertexShader/uRotation), ne CPU kopie. Dřív se tu při
    // otočeném náhledu volala rotateRgbaForPreview() na KAŽDÉM přehrávaném
    // snímku (25–60×/s): nová heap alokace + cache-nepřátelská pixelová
    // smyčka (transpozice u ±90°), řádově MB dat na snímek u FullHD — reálně
    // naměřená příčina sekání přehrávání otočeného videa. Shader otočí jen
    // texturové souřadnice čtyř vrcholů, žádná kopie dat na CPU.
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                 m_currentFrame.width, m_currentFrame.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, m_currentFrame.pixels.data());
    m_displayWidth = m_currentFrame.width;
    m_displayHeight = m_currentFrame.height;
    m_frameDirty = false;
}

void VideoPlayerWidget::resizeGL(int w, int h) {
    glViewport(0, 0, w, h);
}

void VideoPlayerWidget::paintGL() {
    glClear(GL_COLOR_BUFFER_BIT);

    if (!m_currentFrame.isValid()) {
        return;
    }

    uploadTextureIfNeeded();
    if (m_displayWidth <= 0 || m_displayHeight <= 0) {
        return;
    }

    // Aspect-ratio korekce: video se vejde do widgetu s letterboxem.
    // m_displayWidth/Height je nahraná (neotočená) textura — u ±90°
    // náhledového otočení se pro poměr stran musí prohodit, i když se
    // textura samotná už na CPU neotáčí (viz uploadTextureIfNeeded).
    const bool swapDims =
        (m_previewRotationDegrees == 90 || m_previewRotationDegrees == -90);
    const float effectiveWidth = swapDims ? float(m_displayHeight) : float(m_displayWidth);
    const float effectiveHeight = swapDims ? float(m_displayWidth) : float(m_displayHeight);
    float widgetAspect = float(width()) / float(height() > 0 ? height() : 1);
    float videoAspect = effectiveWidth / effectiveHeight;

    float scaleX = 1.0f, scaleY = 1.0f;
    if (videoAspect > widgetAspect) {
        scaleY = widgetAspect / videoAspect;
    } else {
        scaleX = videoAspect / widgetAspect;
    }

    int rotationCode = 0;
    if (m_previewRotationDegrees == 90) rotationCode = 1;
    else if (m_previewRotationDegrees == 180) rotationCode = 2;
    else if (m_previewRotationDegrees == -90) rotationCode = 3;

    m_program.bind();
    m_program.setUniformValue("uScale", QVector2D(scaleX, scaleY));
    m_program.setUniformValue("uRotation", rotationCode);
    m_program.setUniformValue("uTexture", 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_texture);

    m_vao.bind();
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    m_vao.release();

    m_program.release();
}
