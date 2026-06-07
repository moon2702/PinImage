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
class KeyboardGrabber;
class ClipboardManager;

/**
 * @brief Owns all PinWindow instances and routes input events from the
 *        single wl_seat to the correct window.
 *
 * Registers as the global wl_pointer / wl_keyboard listener on the
 * wl_seat.  Events are dispatched by looking up the wl_surface in the
 * internal surfaceMap_ and forwarding to the matching PinWindow's
 * InputHandler.
 *
 * Keyboard shortcuts (Ctrl+Alt+V/O/W/H, Escape) are handled globally
 * regardless of which pin — if any — has keyboard focus.
 */
class PinManager : public QObject {
    Q_OBJECT
public:
    explicit PinManager(WaylandBackend& backend, QObject* parent = nullptr);
    ~PinManager() override;

    /**
     * @brief Create a new pinned window from @p image.
     * @return Unique pin ID, or 0 on failure.
     */
    PinWindow::ID createPin(const QImage& image);

    /** @brief Remove a pin by ID.  Safe to call from any context. */
    void removePin(PinWindow::ID id);

    /** @brief Toggle visibility of all pins (off-screen <-> original position). */
    void toggleAll();

    /** @brief Close and destroy every pin. */
    void closeAll();

    /** @return Current number of pins. */
    int count() const { return static_cast<int>(windows_.size()); }

    /** @brief Find a PinWindow by its wl_surface pointer (O(1)). */
    PinWindow* findBySurface(wl_surface* s) const;

    /** @return The pin that currently has keyboard focus, or nullptr. */
    PinWindow* activeWindow() const { return activeWindow_; }
    void setActiveWindow(PinWindow* pw) { activeWindow_ = pw; }

    /** @brief Register global pointer/keyboard listeners on the wl_seat. */
    void bindInput();

    // ---- Global actions (triggered by shortcuts) ----
    void pasteFromClipboard();
    void openFile();
    void screenshot();
    void debugDumpClipboard();

    /**
     * @brief Global keyboard handler — invoked from the static pmKbdKey
     *        callback regardless of which surface has focus.
     */
    void handleKeyboardKey(uint32_t key, uint32_t state);

    // ---- Dependency injection (called by PinImageApp) ----
    void setGrabber(KeyboardGrabber* g)   { grabber_ = g; }
    void setClipboard(ClipboardManager* c) { clipboard_ = c; }
    void setModifiers(uint32_t m)          { modsDepressed_ = m; }
    uint32_t modifiers() const             { return modsDepressed_; }
    KeyboardGrabber* grabber() const       { return grabber_; }
    ClipboardManager* clipboard() const    { return clipboard_; }

private:
    WaylandBackend& backend_;
    std::vector<std::unique_ptr<PinWindow>> windows_;
    QHash<wl_surface*, PinWindow*> surfaceMap_;
    PinWindow::ID nextId_ = 1;
    PinWindow* activeWindow_ = nullptr;
    bool allVisible_ = true;
    uint32_t modsDepressed_ = 0;
    KeyboardGrabber* grabber_ = nullptr;
    ClipboardManager* clipboard_ = nullptr;
};
