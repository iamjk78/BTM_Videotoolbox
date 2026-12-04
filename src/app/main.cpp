#include "Application.hpp"
#include <QSurfaceFormat>

int main(int argc, char **argv) {
    // OpenGL 3.2 Core Profile — nutné pro GLSL #version 150 core napříč platformami
    // (zejména macOS podporuje moderní GLSL jen v core profilu). Potřeba pro
    // VideoPlayerWidget (karta Porovnání videí).
    QSurfaceFormat format;
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setVersion(3, 2);
    format.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(format);

    Application app(argc, argv);
    return app.exec();
}
