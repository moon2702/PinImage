#pragma once

extern "C" {
#include <wayland-client.h>
}

#include <QPoint>
#include <functional>

/**
 * @brief Detects mouse gestures on a layer-shell surface and invokes
 *        callbacks for drag-to-move, scroll-to-zoom, and edge-resize.
 *
 * One instance per PinWindow. All input handling lives here so the
 * main loop or PinWindow only needs to forward raw Wayland events.
 */
class InputHandler {
public:
    enum class State { Idle, Dragging, Resizing };

    /// Which edge/corner is being dragged for resize.
    enum class Edge {
        None,
        Top, Bottom, Left, Right,
        TopLeft, TopRight, BottomLeft, BottomRight,
    };

    /// Edge detection threshold in pixels.
    static constexpr int kEdgeMargin = 8;

    // ---- Callbacks ----
    /// Called during drag with the current cursor position (surface-relative).
    /// The callee should position the window relative to the drag anchor.
    std::function<void(int cursorX, int cursorY)> onDrag;

    /// Called when a drag finishes (button release).
    std::function<void()> onDragEnd;

    /// Called with (steps) for discrete scroll. +1 = zoom in one notch.
    std::function<void(int steps)> onZoomSteps;

    /// Called with (steps) for Ctrl+scroll. +1 = more opaque one notch.
    std::function<void(int steps)> onOpacitySteps;

    /// Called with (dx, dy, edge) during edge resize.
    std::function<void(int dx, int dy, Edge edge)> onResize;

    /// Called on right-button double-click.
    std::function<void()> onClose;

    // ---- Wayland event forwarders ----
    void onPointerEnter(wl_pointer* pointer, uint32_t serial,
                        wl_surface* surface, wl_fixed_t sx, wl_fixed_t sy);
    void onPointerLeave(wl_pointer* pointer, uint32_t serial,
                        wl_surface* surface);
    void onPointerMotion(wl_pointer* pointer, uint32_t time,
                         wl_fixed_t sx, wl_fixed_t sy);
    void onPointerButton(wl_pointer* pointer, uint32_t serial, uint32_t time,
                         uint32_t button, uint32_t state);
    void onPointerAxis(wl_pointer* pointer, uint32_t time,
                       uint32_t axis, wl_fixed_t value);

    /// Called for discrete scroll steps (more reliable than axis value).
    void onPointerAxisDiscrete(wl_pointer* pointer, uint32_t axis, int32_t discrete);

    void onModifiers(uint32_t modsDepressed);

    // ---- Queries ----
    State state() const { return state_; }
    QPoint cursorPos() const { return cursor_; }

    /// The surface-relative position where the drag started.
    QPoint dragAnchor() const { return dragAnchor_; }

    /// Set window size so edge detection works correctly.
    void setWindowSize(int w, int h) { winW_ = w; winH_ = h; }

    /// Set the serial for set_position / resize requests.
    uint32_t lastSerial() const { return lastSerial_; }

private:
    Edge edgeAt(int x, int y) const;

    State    state_       = State::Idle;
    Edge     activeEdge_  = Edge::None;
    QPoint   cursor_;           // current pointer position (surface-local)
    QPoint   dragAnchor_;       // position where button was pressed
    bool     ctrlHeld_   = false;
    int      winW_       = 0;
    int      winH_       = 0;
    uint32_t lastSerial_ = 0;

    // Double-click detection
    uint32_t lastRightClickTime_ = 0;
    static constexpr uint32_t kDoubleClickMs = 400;
};
