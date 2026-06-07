#pragma once

extern "C" {
#include <wayland-client.h>
}

#include <QPoint>
#include <functional>

/**
 * @brief Detects mouse gestures on a single pin surface.
 *
 * One instance per PinWindow.  Raw Wayland pointer / keyboard modifier
 * events are forwarded into the onPointer* and onModifiers methods; the
 * handler updates its internal state machine and invokes the
 * corresponding std::function callbacks.
 *
 * All coordinates are surface-relative.
 */
class InputHandler {
public:
    /** State machine for the left mouse button. */
    enum class State { Idle, Dragging, Resizing };

    /** Which edge or corner the cursor is on. */
    enum class Edge {
        None,
        Top, Bottom, Left, Right,
        TopLeft, TopRight, BottomLeft, BottomRight,
    };

    /** Distance (px) from the window border that counts as "edge". */
    static constexpr int kEdgeMargin = 8;

    // ---- Callbacks (set by owner) ----

    /** Called during drag with the current surface-relative cursor position. */
    std::function<void(int cursorX, int cursorY)> onDrag;

    /** Called when a drag finishes (button release). */
    std::function<void()> onDragEnd;

    /** Called with discrete scroll steps (±1 per notch). */
    std::function<void(int steps)> onZoomSteps;

    /** Called with discrete steps when Ctrl is held. */
    std::function<void(int steps)> onOpacitySteps;

    /** Called with delta and the active edge during edge resize. */
    std::function<void(int dx, int dy, Edge edge)> onResize;

    /** Called on right-button double-click (<400 ms between clicks). */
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
    void onPointerAxisDiscrete(wl_pointer* pointer, uint32_t axis,
                               int32_t discrete);
    void onModifiers(uint32_t modsDepressed);

    // ---- Queries ----

    State state() const { return state_; }
    QPoint cursorPos() const { return cursor_; }

    /** @brief Surface-relative position where the current drag started. */
    QPoint dragAnchor() const { return dragAnchor_; }

    /** @brief Must be kept up-to-date by the owner for edge detection. */
    void setWindowSize(int w, int h) { winW_ = w; winH_ = h; }

    /** @brief Most recent serial from a pointer event (for set_position). */
    uint32_t lastSerial() const { return lastSerial_; }

private:
    Edge edgeAt(int x, int y) const;

    State    state_       = State::Idle;
    Edge     activeEdge_  = Edge::None;
    QPoint   cursor_;
    QPoint   dragAnchor_;
    bool     ctrlHeld_    = false;
    int      winW_        = 0;
    int      winH_        = 0;
    uint32_t lastSerial_  = 0;
    uint32_t lastRightClickTime_ = 0;
    static constexpr uint32_t kDoubleClickMs = 400;
};
