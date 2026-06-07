#pragma once

#include <QObject>
#include <functional>
#include <memory>

struct wl_surface;
struct zwlr_layer_surface_v1;
class WaylandBackend;
class PinManager;

/**
 * @brief Grabs global keyboard input using an invisible 1x1 layer-shell
 *        surface with KEYBOARD_INTERACTIVITY_EXCLUSIVE.
 *
 * When no pin window has keyboard focus, the compositor routes key events
 * to this hidden surface, enabling global hotkeys.  When a pin gains focus
 * (via pointer enter), we release the exclusive grab so the pin can receive
 * keyboard input normally.
 */
class KeyboardGrabber : public QObject {
    Q_OBJECT
public:
    explicit KeyboardGrabber(WaylandBackend& backend, PinManager& pinMgr,
                             QObject* parent = nullptr);
    ~KeyboardGrabber() override;

    bool init();

    /// Called by PinManager when a pin gains keyboard focus.
    void onPinFocused();
    /// Called by PinManager when all pins lose keyboard focus.
    void onAllPinsBlurred();

private:
    WaylandBackend& backend_;
    PinManager&     pinMgr_;

    wl_surface*              surface_      = nullptr;
    zwlr_layer_surface_v1*   layerSurface_ = nullptr;
    std::unique_ptr<class ShmBuffer> buffer_;
    bool                     exclusive_    = false;

    void setExclusive(bool on);
};
