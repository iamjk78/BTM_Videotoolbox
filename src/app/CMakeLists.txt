# WIN32: na Windows linkuje jako GUI subsystem (bez konzolového okna).
# Na macOS/Linux se tento klíč ignoruje, MACOSX_BUNDLE platí jen pro Apple.
add_executable(BTMVideotoolbox WIN32 MACOSX_BUNDLE
    main.cpp
    Application.cpp
    Application.hpp
    MainWindow.cpp
    MainWindow.hpp
    LauncherWidget.cpp
    LauncherWidget.hpp
    AppHelpDialog.cpp
    AppHelpDialog.hpp
    ContactDialog.cpp
    ContactDialog.hpp
    NewsDialog.cpp
    NewsDialog.hpp
    ToolCardWidget.cpp
    ToolCardWidget.hpp
    PlaceholderToolPage.cpp
    PlaceholderToolPage.hpp
    ImageDropWidget.cpp
    ImageDropWidget.hpp
    ImageMetadataPanel.cpp
    ImageMetadataPanel.hpp
    ImageToVideoPage.cpp
    ImageToVideoPage.hpp
    ImageToVideoWorker.cpp
    ImageToVideoWorker.hpp
    VideoToH26xWorker.cpp
    VideoToH26xWorker.hpp
    VideoToH26xPage.cpp
    VideoToH26xPage.hpp
    VideoToH26xHelpDialog.cpp
    VideoToH26xHelpDialog.hpp
    VideoMergeWorker.cpp
    VideoMergeWorker.hpp
    VideoMergePage.cpp
    VideoMergePage.hpp
    VideoMergeHelpDialog.cpp
    VideoMergeHelpDialog.hpp
    VideowallWorker.cpp
    VideowallWorker.hpp
    VideowallPage.cpp
    VideowallPage.hpp
    VideowallHelpDialog.cpp
    VideowallHelpDialog.hpp
    TrimExtendWorker.cpp
    TrimExtendWorker.hpp
    TrimExtendPage.cpp
    TrimExtendPage.hpp
    TrimExtendHelpDialog.cpp
    TrimExtendHelpDialog.hpp
    GifWorker.cpp
    GifWorker.hpp
    VideoToGifPage.cpp
    VideoToGifPage.hpp
    GifHelpDialog.cpp
    GifHelpDialog.hpp
    ImageResizeWorker.cpp
    ImageResizeWorker.hpp
    ImageResizePage.cpp
    ImageResizePage.hpp
    ImageResizeHelpDialog.cpp
    ImageResizeHelpDialog.hpp
    VideoThumbnailsPage.cpp
    VideoThumbnailsPage.hpp
    VideoThumbnailsHelpDialog.cpp
    VideoThumbnailsHelpDialog.hpp
    LedRingWorker.cpp
    LedRingWorker.hpp
    LedRingPage.cpp
    LedRingPage.hpp
    LedRingHelpDialog.cpp
    LedRingHelpDialog.hpp
    QueuedWorkPage.hpp
    OutputFolderPage.hpp
    ComboBoxStyle.hpp
    OutputLocations.hpp
    OutputLocationsDialog.cpp
    OutputLocationsDialog.hpp
    OutputPathResolver.cpp
    OutputPathResolver.hpp
    EncodeProgressDialog.cpp
    EncodeProgressDialog.hpp
    QueueDialog.cpp
    QueueDialog.hpp
    ImageToVideoHelpDialog.cpp
    ImageToVideoHelpDialog.hpp
    SystemThermalState.hpp
    SystemUsageBar.cpp
    SystemUsageBar.hpp
    TotemTestPage.cpp
    TotemTestPage.hpp
    TotemTestHelpDialog.cpp
    TotemTestHelpDialog.hpp
    ComplexVideoWorker.cpp
    ComplexVideoWorker.hpp
    KodovaniWidget.cpp
    KodovaniWidget.hpp
    KontrolaWidget.cpp
    KontrolaWidget.hpp
    ThumbnailCache.cpp
    ThumbnailCache.hpp
    ScenarioWidget.cpp
    ScenarioWidget.hpp
    MediaProbe.cpp
    MediaProbe.hpp
    VideoHoverPreview.cpp
    VideoHoverPreview.hpp
    MediaPoolStore.cpp
    MediaPoolStore.hpp
    MediaPoolWidget.cpp
    MediaPoolWidget.hpp
    LedShopfrontPage.cpp
    LedShopfrontWorker.cpp
    LedShopfrontWorker.hpp
    LedShopfrontPage.hpp
    LedShopfrontHelpDialog.cpp
    LedShopfrontHelpDialog.hpp
    TotemSourcePanel.cpp
    TotemSourcePanel.hpp
    HalfCropView.cpp
    HalfCropView.hpp
    ExploreVideoPage.cpp
    ExploreVideoPage.hpp
    VideoAnalysisPanel.cpp
    VideoAnalysisPanel.hpp
    VideoExtraInfoPanel.cpp
    VideoExtraInfoPanel.hpp
    ExploreVideoHelpDialog.cpp
    ExploreVideoHelpDialog.hpp
    HoverInfoLabel.cpp
    HoverInfoLabel.hpp
    ScrollToTopButton.cpp
    ScrollToTopButton.hpp
    DockProgress.hpp
    SystemNotifier.hpp
    PlatformThreadGuard.hpp
    FileHistory.cpp
    FileHistory.hpp
    FileHistoryDialog.cpp
    FileHistoryDialog.hpp
    FilmScanAnimation.cpp
    FilmScanAnimation.hpp
    AnimatedTileIcon.cpp
    AnimatedTileIcon.hpp
    CompareFlowAnimation.cpp
    CompareFlowAnimation.hpp
    TranscodeAnimation.cpp
    TranscodeAnimation.hpp
    MergeAnimation.cpp
    MergeAnimation.hpp
    ImageToVideoAnimation.cpp
    ImageToVideoAnimation.hpp
    GifAnimation.cpp
    GifAnimation.hpp
    ShrinkAnimation.cpp
    ShrinkAnimation.hpp
    ThumbnailAnimation.cpp
    ThumbnailAnimation.hpp
    VideowallAnimation.cpp
    VideowallAnimation.hpp
    LedRingAnimation.cpp
    LedRingAnimation.hpp
    LedWallAnimation.cpp
    LedWallAnimation.hpp
    TrimAnimation.cpp
    TrimAnimation.hpp
    TotemScreenAnimation.cpp
    TotemScreenAnimation.hpp
    ComparisonPage.cpp
    ComparisonPage.hpp
    VideoPlayerWidget.cpp
    VideoPlayerWidget.hpp
    VideoOpenWorker.cpp
    VideoOpenWorker.hpp
    MetadataPanel.cpp
    MetadataPanel.hpp
    ComparisonPanel.cpp
    ComparisonPanel.hpp
    SimpleSlider.cpp
    SimpleSlider.hpp
    ZoomDialog.cpp
    ZoomDialog.hpp
    HelpDialog.cpp
    HelpDialog.hpp
    FrameZoomDialog.cpp
    FrameZoomDialog.hpp
    UpdateChecker.cpp
    UpdateChecker.hpp
    GuideOverlay.cpp
    GuideOverlay.hpp
    UpdateWorker.cpp
    UpdateWorker.hpp
    AppIcon.png
)

target_link_libraries(BTMVideotoolbox
    btm_videotoolbox_core
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    Qt6::Concurrent
    # QNetworkAccessManager (UpdateWorker — kontrola aktualizací na GitHubu).
    Qt6::Network
)

target_include_directories(BTMVideotoolbox PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Verze appky — jediný zdroj pravdy je project(VERSION …) v kořenovém
# CMakeLists. Šíří se do kódu přes compile definition APP_VERSION.
target_compile_definitions(BTMVideotoolbox PRIVATE
    APP_VERSION="${PROJECT_VERSION}"
)

# macOS App Bundle nastavení
if(APPLE)
    # Dock progress badge (#29) a systémové notifikace (#32) potřebují
    # Objective-C++ most k Cocoa/UserNotifications API.
    enable_language(OBJCXX)
    target_sources(BTMVideotoolbox PRIVATE DockProgress_mac.mm SystemNotifier_mac.mm PlatformThreadGuard_mac.mm
        SystemThermalState_mac.mm)
    target_link_libraries(BTMVideotoolbox "-framework Cocoa" "-framework UserNotifications")

    set_target_properties(BTMVideotoolbox PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.jirikrejci.BTMVideotoolbox"
        MACOSX_BUNDLE_BUNDLE_NAME "BTM Videotoolbox"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_COPYRIGHT "Copyright © 2026"
        MACOSX_BUNDLE_ICON_FILE "AppIcon"
        # Info.plist generovaný z naší šablony (verze/ikona z jednoho místa).
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
    )

    # AppIcon.png patří do Resources bundlu.
    set_source_files_properties(
        "${CMAKE_CURRENT_SOURCE_DIR}/AppIcon.png"
        PROPERTIES MACOSX_PACKAGE_LOCATION Resources
    )
elseif(WIN32)
    # SystemNotifier_win.cpp: needěláno/needěláno-otestováno (#32) — appka
    # se zatím vyvíjí jen na macOS, kostra tu jen ať build na Windows
    # nezůstane bez implementace SystemNotifier::notify().
    # AppIcon_win.rc zapéká AppIcon.ico (vygenerovaný z AppIcon.png) do
    # .exe — bez něj by appka na Windows měla jen výchozí ikonu Qt.
    target_sources(BTMVideotoolbox PRIVATE
        DockProgress_win.cpp SystemNotifier_win.cpp PlatformThreadGuard_other.cpp
        SystemThermalState_other.cpp
        AppIcon_win.rc)
    # ole32 — CoInitializeEx/CoCreateInstance; uuid — data symbolů
    # CLSID_TaskbarList/IID_ITaskbarList3 (bez knihovny uuid.lib jen
    # deklarované v shobjidl.h, bez jejich skutečných dat — linker by
    # hlásil unresolved external). DockProgress_win.cpp, ITaskbarList3 —
    # progress na ikoně appky v taskbaru, #29.
    target_link_libraries(BTMVideotoolbox ole32 uuid)

    # Ověření podpisu instalátoru aktualizace (ECDSA P-256 přes Windows CNG).
    target_sources(BTMVideotoolbox PRIVATE UpdateSignature.cpp UpdateSignature.hpp)
    target_link_libraries(BTMVideotoolbox bcrypt)
    # Samotest pro CI (mimo adresář appky, ať se nebalí do instalátoru).
    add_executable(update_signature_test ${CMAKE_SOURCE_DIR}/tests/update_signature_test.cpp UpdateSignature.cpp)
    target_include_directories(update_signature_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(update_signature_test bcrypt)
    set_target_properties(update_signature_test PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
else()
    target_sources(BTMVideotoolbox PRIVATE PlatformThreadGuard_other.cpp SystemThermalState_other.cpp)
endif()
