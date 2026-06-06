#include <QGuiApplication>
#include <QImage>
#include <QDebug>
#include <QCommandLineParser>

#include "wayland/wayland_backend.h"
#include "core/pin_manager.h"
#include "core/pin_manager.h"

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("pinimage");
    app.setApplicationVersion("0.4.0");

    // ---- Parse arguments ----
    QCommandLineParser parser;
    parser.setApplicationDescription("Pin images on top of the Wayland desktop.");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("image", "Image file(s) to pin.", "[image...]");
    parser.process(app);

    // ---- Connect to Wayland ----
    WaylandBackend backend;
    if (!backend.init()) {
        qCritical() << "WaylandBackend init failed.";
        return 1;
    }

    // ---- Create PinManager (handles all input routing) ----
    PinManager pinMgr(backend);
    pinMgr.bindInput();

    // ---- Load initial images from command line ----
    QStringList images = parser.positionalArguments();
    if (images.isEmpty()) {
        qDebug() << "No images specified. Ctrl+V paste | Ctrl+O open | Ctrl+W close | ESC close";
    } else {
        for (const auto& path : images) {
            QImage img(path);
            if (img.isNull()) {
                qWarning() << "Failed to load:" << path;
                continue;
            }
            pinMgr.createPin(img);
        }
    }

    qDebug() << "PinImage started with" << pinMgr.count() << "pin(s).";

    // ---- Event loop ----
    bool running = true;
    while (running) {
        app.processEvents(QEventLoop::AllEvents, 10);
        backend.dispatch();
        // Quit when all pins are closed.
        if (pinMgr.count() == 0) {
            // Wait a moment for new pins (clipboard paste creates them).
            // Actually, keep running so user can Ctrl+V to create new pins.
            // Only quit on explicit signal or when all windows closed + timeout? No.
            // For now: keep running indefinitely (Ctrl+C to quit).
        }
    }

    pinMgr.closeAll();
    qDebug() << "PinImage exited.";
    return 0;
}
