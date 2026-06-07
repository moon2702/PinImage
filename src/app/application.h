#pragma once

#include <QApplication>
#include <QLockFile>
#include <memory>

class WaylandBackend;
class PinManager;
class KeyboardGrabber;
class ClipboardManager;
class TrayManager;
class SignalHandler;

/**
 * @brief Top-level application object — owns the full lifecycle.
 *
 * Created in main() after the optional daemon fork.  Construction sets up
 * the lock file; initWayland() / initPinSystem() wire up every subsystem;
 * run() enters the Qt event loop.
 */
class PinImageApp : public QApplication {
public:
    PinImageApp(int& argc, char** argv);
    ~PinImageApp() override;

    /**
     * @brief Connect to the Wayland compositor.
     * @return false if the connection or required globals are unavailable.
     */
    bool initWayland();

    /**
     * @brief Create all subsystems: signals, pins, hotkeys, clipboard, tray.
     * @param imagePaths  Optional initial images from the command line.
     */
    void initPinSystem(const QStringList& imagePaths);

    /** @brief Enter the Qt event loop.  Blocks until quit. */
    int run();

private:
    QLockFile lockFile_;
    std::unique_ptr<WaylandBackend>    backend_;
    std::unique_ptr<PinManager>        pinMgr_;
    std::unique_ptr<KeyboardGrabber>   grabber_;
    std::unique_ptr<ClipboardManager>  clipboard_;
    std::unique_ptr<TrayManager>       tray_;
    std::unique_ptr<SignalHandler>     sigHandler_;
};
