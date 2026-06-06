#include "input/input_handler.h"
#include <QDebug>
#include <cmath>
#include <linux/input-event-codes.h>

// ---- Edge detection ----

InputHandler::Edge InputHandler::edgeAt(int x, int y) const
{
    bool top    = (y <= kEdgeMargin);
    bool bottom = (y >= winH_ - kEdgeMargin);
    bool left   = (x <= kEdgeMargin);
    bool right  = (x >= winW_ - kEdgeMargin);

    if (top && left)       return Edge::TopLeft;
    if (top && right)      return Edge::TopRight;
    if (bottom && left)    return Edge::BottomLeft;
    if (bottom && right)   return Edge::BottomRight;
    if (top)               return Edge::Top;
    if (bottom)            return Edge::Bottom;
    if (left)              return Edge::Left;
    if (right)             return Edge::Right;
    return Edge::None;
}

// ---- Pointer events ----

void InputHandler::onPointerEnter(wl_pointer* pointer, uint32_t serial,
                                  wl_surface* surface, wl_fixed_t sx, wl_fixed_t sy)
{
    Q_UNUSED(pointer)
    Q_UNUSED(serial)
    Q_UNUSED(surface)
    cursor_ = QPoint(wl_fixed_to_int(sx), wl_fixed_to_int(sy));
}

void InputHandler::onPointerLeave(wl_pointer* pointer, uint32_t serial,
                                  wl_surface* surface)
{
    Q_UNUSED(pointer)
    Q_UNUSED(serial)
    Q_UNUSED(surface)
    // Cancel any ongoing drag/resize when the pointer leaves.
    if (state_ != State::Idle) {
        if (onDragEnd && state_ == State::Dragging)
            onDragEnd();
        state_ = State::Idle;
        activeEdge_ = Edge::None;
    }
}

void InputHandler::onPointerMotion(wl_pointer* pointer, uint32_t time,
                                   wl_fixed_t sx, wl_fixed_t sy)
{
    Q_UNUSED(pointer)
    Q_UNUSED(time)

    QPoint prev = cursor_;
    cursor_ = QPoint(wl_fixed_to_int(sx), wl_fixed_to_int(sy));

    switch (state_) {
    case State::Dragging:
        // Pass cursor position (not delta) — caller computes absolute
        // position relative to the drag anchor to avoid feedback loop
        // from surface-relative coordinate changes after set_margin.
        if (onDrag) onDrag(cursor_.x(), cursor_.y());
        break;
    case State::Resizing: {
        int dx = cursor_.x() - prev.x();
        int dy = cursor_.y() - prev.y();
        if (onResize) onResize(dx, dy, activeEdge_);
        break;
    }
    case State::Idle:
        break;
    }
}

void InputHandler::onPointerButton(wl_pointer* pointer, uint32_t serial,
                                   uint32_t time, uint32_t button, uint32_t state)
{
    Q_UNUSED(pointer)
    lastSerial_ = serial;

    bool pressed = (state == WL_POINTER_BUTTON_STATE_PRESSED);

    if (button == BTN_LEFT) {
        if (pressed) {
            dragAnchor_ = cursor_;
            Edge e = edgeAt(cursor_.x(), cursor_.y());
            if (e != Edge::None) {
                state_ = State::Resizing;
                activeEdge_ = e;
                qDebug() << "[input] RESIZE start edge:" << static_cast<int>(e)
                         << "anchor:" << dragAnchor_.x() << "," << dragAnchor_.y();
            } else {
                state_ = State::Dragging;
                qDebug() << "[input] DRAG start anchor:" << dragAnchor_.x() << "," << dragAnchor_.y();
            }
        } else {
            // Release
            if (state_ == State::Dragging && onDragEnd)
                onDragEnd();
            state_ = State::Idle;
            activeEdge_ = Edge::None;
        }
    }
    else if (button == BTN_RIGHT) {
        if (pressed) {
            // Double-click detection
            if (time - lastRightClickTime_ < kDoubleClickMs) {
                if (onClose) onClose();
                lastRightClickTime_ = 0;
            } else {
                lastRightClickTime_ = time;
            }
        }
    }
}

void InputHandler::onPointerAxis(wl_pointer* pointer, uint32_t time,
                                 uint32_t axis, wl_fixed_t value)
{
    Q_UNUSED(pointer)
    Q_UNUSED(time)
    Q_UNUSED(axis)
    Q_UNUSED(value)
    // We rely on axis_discrete for consistent scroll behaviour.
    // The raw axis value is device-dependent and unreliable for our use case.
}

void InputHandler::onPointerAxisDiscrete(wl_pointer* pointer, uint32_t axis,
                                         int32_t discrete)
{
    Q_UNUSED(pointer)
    if (axis != WL_POINTER_AXIS_VERTICAL_SCROLL) return;

    qDebug() << "[scroll] axis_discrete:" << discrete
             << "ctrl:" << ctrlHeld_;

    if (ctrlHeld_) {
        if (onOpacitySteps) onOpacitySteps(discrete);
    } else {
        if (onZoomSteps) onZoomSteps(discrete);
    }
}

void InputHandler::onModifiers(uint32_t modsDepressed)
{
    ctrlHeld_ = (modsDepressed & 4); // Ctrl bit in Wayland modifiers
}
