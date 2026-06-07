#include <QApplication>
#include <QImage>
#include <QDebug>
#include <QCommandLineParser>
#include <QStandardPaths>
#include <QLockFile>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <cstdlib>
#include <cstring>

#include "wayland/wayland_backend.h"
#include "core/pin_manager.h"
#include "daemon/signal_handler.h"
#include "tray/tray_manager.h"
#include "hotkeys/keyboard_grabber.h"
#include "capture/clipboard_manager.h"

// ---- Daemon helpers ----

static bool parseDaemonFlag(int argc, char* argv[])
{
    for (int i = 1; i < argc; ++i)
        if (strcmp(argv[i], "--daemon") == 0) return true;
    return false;
}

static void daemonize()
{
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); _exit(1); }
    if (pid > 0) _exit(0);
    if (setsid() < 0) { perror("setsid"); _exit(1); }
    pid = fork();
    if (pid < 0) { perror("fork2"); _exit(1); }
    if (pid > 0) _exit(0);
    umask(0);
    int fd = open("/dev/null", O_RDWR);
    if (fd >= 0) {
        dup2(fd, STDIN_FILENO);
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if (fd > 2) close(fd);
    }
}

// ---- Main ----

int main(int argc, char* argv[])
{
    // Detect --daemon BEFORE QApplication (must fork before Wayland connect).
    bool daemonMode = parseDaemonFlag(argc, argv);
    if (daemonMode) daemonize();

    QApplication app(argc, argv);
    app.setApplicationName("pinimage");
    app.setApplicationVersion("0.5.0");
    app.setQuitOnLastWindowClosed(false);

    // Single-instance guard.
    QLockFile lockFile(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
                       + "/pinimage.lock");
    lockFile.setStaleLockTime(0);
    if (!lockFile.tryLock(100)) {
        qCritical() << "Another instance is already running.";
        return 1;
    }

    // ---- Parse arguments ----
    QCommandLineParser parser;
    parser.setApplicationDescription("Pin images on top of the Wayland desktop.");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"daemon", "Run as background daemon (detach from terminal)."});
    parser.addPositionalArgument("image", "Image file(s) to pin.", "[image...]");
    parser.process(app);

    // ---- Signal handling (polled, will fire during app.exec) ----
    SignalHandler sigHandler;

    // ---- Connect to Wayland ----
    WaylandBackend backend;
    if (!backend.init()) {
        qCritical() << "WaylandBackend init failed.";
        return 1;
    }

    // ---- PinManager + KeyboardGrabber (global hotkeys) ----
    PinManager pinMgr(backend);
    pinMgr.bindInput();

    KeyboardGrabber grabber(backend, pinMgr);
    if (!grabber.init()) {
        qWarning() << "KeyboardGrabber init failed — shortcuts only work when a pin has focus.";
    }
    pinMgr.grabber_ = &grabber;

    // ---- Clipboard (raw Wayland, our connection) ----
    ClipboardManager clipMgr(backend);
    if (!clipMgr.init()) {
        qWarning() << "Clipboard init failed — paste won't work.";
    }
    pinMgr.clipboard_ = &clipMgr;

    // ---- System tray ----
    TrayManager tray(pinMgr);
    tray.show();

    // ---- Load initial images ----
    for (const auto& path : parser.positionalArguments()) {
        QImage img(path);
        if (img.isNull()) {
            qWarning() << "Failed to load:" << path;
            continue;
        }
        pinMgr.createPin(img);
    }

    qDebug() << "PinImage" << app.applicationVersion()
             << "started." << pinMgr.count() << "pin(s)."
             << (daemonMode ? "[daemon]" : "");

    // Set quit handler now that pinMgr exists.
    sigHandler.onQuit = [&]() {
        pinMgr.closeAll();
        QApplication::exit(0);
    };

    int ret = app.exec();

    // Cleanup (in case event loop exits without signal)
    pinMgr.closeAll();
    lockFile.unlock();
    qDebug() << "PinImage exited.";
    return ret;
}
