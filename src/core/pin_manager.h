#pragma once

#include <QObject>
#include <QImage>
#include <QHash>
#include <memory>
#include <vector>
#include "core/pin_window.h"

struct wl_seat;
struct wl_pointer;
struct wl_keyboard;
class WaylandBackend;
class ClipboardSource;
class KeyboardGrabber;
class ClipboardManager;

/**
 * @brief Owns all PinWindow instances and routes input events.
 *
 * Registered as the global pointer/keyboard listener on the wl_seat.
 * Routes events to the correct PinWindow via surface→window lookup.
 */
class PinManager : public QObject {
    Q_OBJECT
public:
    explicit PinManager(WaylandBackend& backend, QObject* parent = nullptr);
    ~PinManager() override;

    /// Create a new pinned window from an image (copied).
    PinWindow::ID createPin(const QImage& image);

    /// Remove a pin by ID.
    void removePin(PinWindow::ID id);

    /// Toggle visibility of all pins.
    void toggleAll();

    /// Close all pins.
    void closeAll();

    /// Current number of pins.
    int count() const { return static_cast<int>(windows_.size()); }

    /// Look up a PinWindow by its wl_surface pointer.
    PinWindow* findBySurface(wl_surface* s) const;

    /// Currently focused PinWindow (may be null).
    PinWindow* activeWindow() const { return activeWindow_; }
    void setActiveWindow(PinWindow* pw) { activeWindow_ = pw; }

    /// Called once after seat is available — binds global input listeners.
    void bindInput();

    // Global actions (triggered by keyboard shortcuts).
    void pasteFromClipboard();
    void openFile();
    void screenshot();
    void debugDumpClipboard();

    // Keyboard event handler (exposed for static callbacks).
    void handleKeyboardKey(uint32_t key, uint32_t state);

    // Accessed by static callbacks.
    uint32_t modsDepressed_ = 0;
    KeyboardGrabber* grabber_ = nullptr;
    ClipboardManager* clipboard_ = nullptr;

private:
    WaylandBackend& backend_;
    std::vector<std::unique_ptr<PinWindow>> windows_;
    QHash<wl_surface*, PinWindow*> surfaceMap_;
    PinWindow::ID nextId_ = 1;
    PinWindow* activeWindow_ = nullptr;
    bool allVisible_ = true;
};
