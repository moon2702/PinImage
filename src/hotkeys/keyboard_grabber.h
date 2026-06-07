#pragma once

#include <QObject>
#include <functional>
#include <memory>

struct wl_surface;
struct zwlr_layer_surface_v1;
class WaylandBackend;
class PinManager;
class ShmBuffer;

/**
 * @brief Grabs global keyboard input using a 1×1 invisible layer-shell
 *        surface with KEYBOARD_INTERACTIVITY_EXCLUSIVE.
 *
 * When no pin window has keyboard focus the compositor routes key events
 * to this hidden surface.  PinManager's existing wl_keyboard listener
 * (installed on the seat) receives those events and dispatches them
 * through handleKeyboardKey() — so no extra keyboard listener is needed
 * here beyond the surface itself.
 */
class KeyboardGrabber : public QObject {
    Q_OBJECT
public:
    explicit KeyboardGrabber(WaylandBackend& backend, PinManager& pinMgr,
                             QObject* parent = nullptr);
    ~KeyboardGrabber() override;

    /** @brief Create the 1×1 EXCLUSIVE surface.  Call once after bindInput. */
    bool init();

    /** @brief Notified by PinManager when a pin receives keyboard focus. */
    void onPinFocused();

    /** @brief Notified by PinManager when all pins lose keyboard focus. */
    void onAllPinsBlurred();

private:
    void setExclusive(bool on);

    WaylandBackend& backend_;
    PinManager&     pinMgr_;

    wl_surface*              surface_      = nullptr;
    zwlr_layer_surface_v1*   layerSurface_ = nullptr;
    std::unique_ptr<ShmBuffer> buffer_;
    bool                     exclusive_    = false;
};
