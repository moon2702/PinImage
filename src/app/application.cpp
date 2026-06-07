#include "app/application.h"

#include "wayland/wayland_backend.h"
#include "core/pin_manager.h"
#include "hotkeys/keyboard_grabber.h"
#include "capture/clipboard_manager.h"
#include "tray/tray_manager.h"
#include "daemon/signal_handler.h"

#include <QDebug>
#include <QImage>
#include <QStandardPaths>

PinImageApp::PinImageApp(int& argc, char** argv)
    : QApplication(argc, argv)
    , lockFile_(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
                + "/pinimage.lock")
{
    setApplicationName("pinimage");
    setApplicationVersion("0.5.0");
    setQuitOnLastWindowClosed(false);

    lockFile_.setStaleLockTime(0);
    if (!lockFile_.tryLock(100)) {
        qCritical() << "Another instance is already running.";
        std::exit(1);
    }
}

PinImageApp::~PinImageApp()
{
    if (pinMgr_) pinMgr_->closeAll();
    lockFile_.unlock();
}

bool PinImageApp::initWayland()
{
    backend_ = std::make_unique<WaylandBackend>();
    if (!backend_->init()) {
        qCritical() << "WaylandBackend init failed.";
        return false;
    }
    return true;
}

void PinImageApp::initPinSystem(const QStringList& imagePaths)
{
    // Signal handler
    sigHandler_ = std::make_unique<SignalHandler>();
    sigHandler_->onQuit = [this]() { exit(0); };

    // Pin manager + input routing
    pinMgr_ = std::make_unique<PinManager>(*backend_);
    pinMgr_->bindInput();

    // Global hotkey grabber
    grabber_ = std::make_unique<KeyboardGrabber>(*backend_, *pinMgr_);
    if (!grabber_->init()) {
        qWarning() << "KeyboardGrabber init failed.";
    }
    pinMgr_->setGrabber(grabber_.get());

    // Clipboard
    clipboard_ = std::make_unique<ClipboardManager>(*backend_);
    if (!clipboard_->init()) {
        qWarning() << "Clipboard init failed.";
    }
    pinMgr_->setClipboard(clipboard_.get());

    // System tray
    tray_ = std::make_unique<TrayManager>(*pinMgr_);
    tray_->show();

    // Load initial images
    for (const auto& path : imagePaths) {
        QImage img(path);
        if (img.isNull()) {
            qWarning() << "Failed to load:" << path;
            continue;
        }
        pinMgr_->createPin(img);
    }
}

int PinImageApp::run()
{
    qDebug() << "PinImage" << applicationVersion()
             << "started." << (pinMgr_ ? pinMgr_->count() : 0) << "pin(s).";
    return exec();
}
