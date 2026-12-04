#include "MainWindow.hpp"
#include "LauncherWidget.hpp"
#include "ComparisonPage.hpp"
#include "ImageToVideoPage.hpp"
#include "VideoToH26xPage.hpp"
#include "VideoMergePage.hpp"
#include "VideowallPage.hpp"
#include "TrimExtendPage.hpp"
#include "VideoToGifPage.hpp"
#include "ImageResizePage.hpp"
#include "ExploreVideoPage.hpp"
#include "VideoThumbnailsPage.hpp"
#include "LedRingPage.hpp"
#include "LedShopfrontPage.hpp"
#include "TotemTestPage.hpp"
#include "SystemUsageBar.hpp"
#include "FileHistoryDialog.hpp"
#include "QueuedWorkPage.hpp"
#include "OutputFolderPage.hpp"
#include "UpdateChecker.hpp"
#include "NewsDialog.hpp"
#include "DockProgress.hpp"
#include <QAbstractButton>
#include <QPushButton>
#include <QStackedWidget>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QProgressDialog>
#include <QSettings>
#include <QTimer>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMessageBox>
#include <QDesktopServices>
#include <QDir>
#include <QUrl>
#include <algorithm>
#include <QScreen>

namespace {
constexpr const char *kSettingsWindowGeometryKey = "window/geometry";
// Launcher má 4 dlaždice vedle sebe (1200 px), stránky nástrojů jsou navržené
// na užší okno (950 px) — okno se při vstupu do nástroje zúží a při návratu
// na launcher zase rozšíří (viz applyContentWidth()).
constexpr int kLauncherWidth = 1200;
constexpr int kToolPageWidth = 950;
constexpr const char *kSettingsLastSeenVersionKey = "app/lastSeenVersion";

QString windowTitleFor(const QString &suffix = QString()) {
    QString title = QString("BTM Videotoolbox %1").arg(QCoreApplication::applicationVersion());
    if (!suffix.isEmpty()) {
        title += " — " + suffix;
    }
    return title;
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    // Šířka je pevná (mění se jen přepnutím launcher/nástroj, viz
    // applyContentWidth()) — appka se do strany neroztahuje, jen výška
    // zůstává měnitelná.
    setFixedWidth(kLauncherWidth);
    setMinimumHeight(700);
    resize(kLauncherWidth, 700);

    // Windows implementace (ITaskbarList3) potřebuje HWND hlavního okna —
    // zaregistrovat hned na začátku, ať je to hotové dřív, než první
    // encode session zavolá DockProgress::setPercent(). Na macOS no-op.
    DockProgress::init(this);

    // [levá část (pevná šířka) | dokovací sloupec]. Sloupec je od horního okraje
    // okna a využívá ho stránka (např. pool médií), která okno rozšiřuje doprava.
    auto container = new QWidget(this);
    auto rootLayout = new QHBoxLayout(container);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_leftColumn = new QWidget(container);
    m_leftColumn->setFixedWidth(kLauncherWidth);
    auto containerLayout = new QVBoxLayout(m_leftColumn);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(0);
    rootLayout->addWidget(m_leftColumn);

    auto sideDock = new QWidget(container);
    sideDock->setObjectName("sideDock");
    auto dockLayout = new QVBoxLayout(sideDock);
    dockLayout->setContentsMargins(0, 0, 0, 0);
    sideDock->hide();
    rootLayout->addWidget(sideDock, 1);

    m_usageBar = new SystemUsageBar(m_leftColumn);
    containerLayout->addWidget(m_usageBar);

    m_stack = new QStackedWidget(m_leftColumn);
    containerLayout->addWidget(m_stack);

    setCentralWidget(container);

    m_usageTimer = new QTimer(this);
    connect(m_usageTimer, &QTimer::timeout, m_usageBar, &SystemUsageBar::refresh);
    m_usageTimer->start(1000);
    m_usageBar->refresh();  // hned při startu, nečekat na první tik

    connect(m_usageBar, &SystemUsageBar::historyRequested, this, [this] {
        if (!m_historyDialog) {
            m_historyDialog = new FileHistoryDialog(this);
        }
        m_historyDialog->show();
        m_historyDialog->raise();
    });

    connect(m_usageBar, &SystemUsageBar::openCurrentOutputFolderRequested, this, [this] {
        auto *outputPage = dynamic_cast<OutputFolderPage *>(m_stack->currentWidget());
        const QString dir = outputPage ? outputPage->currentOutputDir() : QString();
        if (dir.isEmpty() || !QDir(dir).exists()) {
            QMessageBox::information(this, "Otevřít cílovou složku",
                "Cílová složka není k dispozici.");
            return;
        }
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });

    auto launcher = new LauncherWidget(this);
    connect(launcher, &LauncherWidget::toolRequested,
            this, &MainWindow::onToolRequested);
    m_stack->addWidget(launcher);
    // Launcher (index 0) není OutputFolderPage — schovat rovnou na startu,
    // ať se v hlavním přehledu dlaždic vůbec neukážou.
    m_usageBar->setOutputControlsVisible(false);

    m_updateChecker = new UpdateChecker(this);
    connect(launcher, &LauncherWidget::updateCheckRequested, this, [this] {
        m_updateChecker->checkForUpdates(/*silent=*/false);
    });

    connect(m_updateChecker, &UpdateChecker::upToDate, this, [this](bool silent) {
        if (!silent) {
            QMessageBox::information(this, "Aktualizace", "Máte nainstalovanou nejnovější verzi.");
        }
    });
    connect(m_updateChecker, &UpdateChecker::checkFailed, this,
            [this](const QString &error, bool silent) {
        if (!silent) {
            QMessageBox::warning(this, "Aktualizace", "Kontrola aktualizací selhala:\n" + error);
        }
    });
    connect(m_updateChecker, &UpdateChecker::installFailed, this, [this](const QString &error) {
        QMessageBox::warning(this, "Aktualizace", "Instalace selhala:\n" + error);
    });
    // Instalátor už běží (mimo appku, QProcess::startDetached) — zavřít
    // appku, ať instalátor může přepsat její soubory (Inno Setup
    // CloseApplications by appku zavřel i sám, tohle je jen rychlejší a
    // bez případného dotazu na zavření běžících procesů).
    connect(m_updateChecker, &UpdateChecker::installerStarted, this, [this] {
        m_installerRunning = true;
        close();
    });

    connect(m_updateChecker, &UpdateChecker::updateAvailable, this,
            [this](const QString &version, const QString &releaseUrl, const QString &installerUrl,
                   const QString &checksumUrl, const QString &installerFileName) {
        // Bez instalátoru (jiná platforma než Windows, nebo vydání instalátor
        // nemá) se nová verze neinstaluje z appky — jen odkaz na stránku vydání.
        const bool canInstall = !installerUrl.isEmpty();

        QMessageBox box(this);
        box.setIcon(QMessageBox::Information);
        box.setWindowTitle("Dostupná aktualizace");
        box.setText(QString("Je k dispozici nová verze %1 (teď máte %2).")
                        .arg(version, QCoreApplication::applicationVersion()));
        QAbstractButton *actionBtn = box.addButton(
            canInstall ? "Aktualizovat" : "Otevřít stránku vydání", QMessageBox::AcceptRole);
        box.addButton("Později", QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() != actionBtn) {
            return;
        }

        if (!canInstall) {
            QDesktopServices::openUrl(QUrl(releaseUrl));
            return;
        }

        // Na nezpracovanou frontu se ptát TEĎ, ne až v closeEvent() po
        // installerStarted — tam už by instalátor běžel a přepisoval
        // soubory appky, zatímco odpověď "Ne" by appku nechala otevřenou.
        if (!confirmDiscardQueue(m_stack->currentWidget())) {
            return;
        }

        // WA_DeleteOnClose — bez něj close() dialog jen skryje a každý
        // další pokus o aktualizaci nechá viset další instanci i její
        // spojení na signály UpdateCheckeru.
        auto *progress = new QProgressDialog("Stahuji aktualizaci…", "Skrýt", 0, 100, this);
        progress->setAttribute(Qt::WA_DeleteOnClose);
        progress->setWindowModality(Qt::WindowModal);
        progress->setMinimumDuration(0);
        progress->setAutoClose(true);
        connect(m_updateChecker, &UpdateChecker::downloadProgress, progress,
                [progress](qint64 received, qint64 total) {
            if (total > 0) {
                progress->setValue(static_cast<int>(received * 100 / total));
            }
        });
        connect(m_updateChecker, &UpdateChecker::installerStarted, progress, &QProgressDialog::close);
        connect(m_updateChecker, &UpdateChecker::installFailed, progress, &QProgressDialog::close);

        m_updateChecker->downloadAndInstall(installerUrl, checksumUrl, installerFileName);
    });

    // Tichá kontrola krátce po startu — appka se spouští manuálně a
    // nepříliš často, netřeba ukládat interval/poslední kontrolu do
    // QSettings (žádná konfigurovatelnost, kterou nikdo nežádal).
    QTimer::singleShot(3000, this, [this] {
        m_updateChecker->checkForUpdates(/*silent=*/true);
    });

    // Titulek okna ukazuje, ve které dlaždici uživatel právě je (viz
    // onToolRequested) — při návratu na launcher (index 0, jediné místo,
    // kam se všechny "← Zpět" navigace vrací) se zase vynuluje na obecný
    // název appky, ať se to nemusí opakovat v každém backRequested handleru.
    connect(m_stack, &QStackedWidget::currentChanged, this, [this](int index) {
        if (index == 0) {
            setWindowTitle(windowTitleFor());
        }
        applyContentWidth(index == 0 ? kLauncherWidth : kToolPageWidth);
        // Zaškrtávátko i "Otevřít cílovou složku" dávají smysl jen na
        // stránkách s výstupem (OutputFolderPage) — jinde (launcher,
        // Prozkoumat video, Porovnání videí…) se schovají.
        m_usageBar->setOutputControlsVisible(
            dynamic_cast<OutputFolderPage *>(m_stack->widget(index)) != nullptr);
    });

    // Obnovit velikost/pozici z minulého spuštění, pokud existuje — jinak
    // zůstává výchozí velikost nastavená výše.
    const QByteArray geometry = QSettings().value(kSettingsWindowGeometryKey).toByteArray();
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }
    // Appka startuje vždy na launcheru; uložená geometrie může mít šířku
    // z nástroje (950 px) nebo i s rozšířením o pool.
    applyContentWidth(kLauncherWidth);

    setWindowTitle(windowTitleFor());

    // Po aktualizaci appka nahradí svoje soubory a znovu se spustí (viz
    // installerStarted) — při tomhle prvním spuštění nové verze si
    // uživatel zaslouží vidět, co se změnilo, bez nutnosti sám kliknout
    // na "Novinky". Při úplně prvním spuštění appky (žádná zapsaná verze
    // ještě) se nic neukazuje, není s čím srovnávat.
    const QString lastSeenVersion = QSettings().value(kSettingsLastSeenVersionKey).toString();
    const QString currentVersion = QCoreApplication::applicationVersion();
    if (!lastSeenVersion.isEmpty() && lastSeenVersion != currentVersion) {
        QTimer::singleShot(0, this, [this] {
            NewsDialog dlg(this);
            dlg.exec();
        });
    }
    QSettings().setValue(kSettingsLastSeenVersionKey, currentVersion);
}

// Přepne šířku okna (a levého sloupce) na zadanou. Okno se při nedostatku
// místa vpravo posune doleva, ať nevyjede mimo obrazovku; výška se nemění.
void MainWindow::applyContentWidth(int width) {
    if (isFullScreen() || this->width() == width) {
        return;
    }
    m_leftColumn->setFixedWidth(width);
    setFixedWidth(width);
    int x = this->x();
    if (screen()) {
        const QRect available = screen()->availableGeometry();
        x = std::max(available.left(), std::min(x, available.right() + 1 - width));
    }
    setGeometry(x, y(), width, height());
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (!m_installerRunning && !confirmDiscardQueue(m_stack->currentWidget())) {
        event->ignore();
        return;
    }
    QSettings().setValue(kSettingsWindowGeometryKey, saveGeometry());
    QMainWindow::closeEvent(event);
}

bool MainWindow::confirmDiscardQueue(QWidget *page) {
    auto *queued = dynamic_cast<QueuedWorkPage *>(page);
    if (!queued || !queued->hasUnfinishedQueue()) {
        return true;
    }
    const auto answer = QMessageBox::question(this, "Nezpracovaná fronta",
        "Ve frontě jsou nezpracované úkoly. Opravdu chcete pokračovat?\n"
        "Fronta bude vyprázdněna.",
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return false;
    }
    queued->clearQueue();
    return true;
}

void MainWindow::onToolRequested(const QString &id, const QString &title) {
    QWidget *page = createToolPage(id);
    if (!page) {
        return;
    }
    m_stack->addWidget(page);
    m_stack->setCurrentWidget(page);
    setWindowTitle(windowTitleFor(title));
}

template <typename PageT>
QWidget *MainWindow::makeToolPage() {
    auto page = new PageT(this);
    connect(page, &PageT::backRequested, this, [this, page] {
        // U stránek bez fronty (nejsou QueuedWorkPage) vrátí
        // confirmDiscardQueue() vždy true — netřeba rozlišovat tady.
        if (!confirmDiscardQueue(page)) {
            return;
        }
        m_stack->setCurrentIndex(0);
        m_stack->removeWidget(page);
        page->deleteLater();
    });
    return page;
}

QWidget *MainWindow::createToolPage(const QString &id) {
    if (id == "prozkoumat_video") return makeToolPage<ExploreVideoPage>();
    if (id == "porovnani") return makeToolPage<ComparisonPage>();
    if (id == "obrazek_na_video") return makeToolPage<ImageToVideoPage>();
    if (id == "prekodovani") return makeToolPage<VideoToH26xPage>();
    if (id == "spojovani") return makeToolPage<VideoMergePage>();
    if (id == "videowall") return makeToolPage<VideowallPage>();
    if (id == "zkraceni_prodlouzeni") return makeToolPage<TrimExtendPage>();
    if (id == "video_na_gif") return makeToolPage<VideoToGifPage>();
    if (id == "zmenseni_obrazku") return makeToolPage<ImageResizePage>();
    if (id == "nahledy_videa") return makeToolPage<VideoThumbnailsPage>();
    if (id == "led_prstenec") return makeToolPage<LedRingPage>();
    if (id == "test_totem_31015") return makeToolPage<TotemTestPage>();
    if (id == "led_velkoformat") return makeToolPage<LedShopfrontPage>();

    // Nedostupné karty toolRequested nikdy nevydávají — sem reálně
    // nepřijde jiné id.
    return nullptr;
}
