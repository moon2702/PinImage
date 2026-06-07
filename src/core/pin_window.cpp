#include "core/pin_window.h"

#include <QDebug>
#include "wayland/wayland_backend.h"
#include "wayland/shm_buffer.h"
#include "input/input_handler.h"
#include "render/qt_renderer.h"

#define namespace shell_namespace
extern "C" {
#include "layer-shell-client-protocol.h"
}
#undef namespace

// ---------------------------------------------------------------------------
// Static callback trampolines — one set per PinWindow, routed via wl_proxy data
// ---------------------------------------------------------------------------
struct PinWindowCallbacks {
    PinWindow* self;
    // We store listeners per-instance.
    zwlr_layer_surface_v1_listener layerSurface;
    wl_pointer_listener            pointer;
    wl_keyboard_listener           keyboard;
};

// ---------------------------------------------------------------------------
// Layer surface callbacks
// ---------------------------------------------------------------------------
static void lscConfigure(void* data, zwlr_layer_surface_v1* s,
                         uint32_t serial, uint32_t w, uint32_t h)
{
    auto* pw = static_cast<PinWindow*>(data);
    zwlr_layer_surface_v1_ack_configure(s, serial);
    if (w > 0 && h > 0) { pw->resize(w, h); }
}

static void lscClosed(void* data, zwlr_layer_surface_v1*)
{
    auto* pw = static_cast<PinWindow*>(data);
    pw->close();
}

// ---------------------------------------------------------------------------
// Pointer callbacks
// ---------------------------------------------------------------------------
static void ptrEnter(void* data, wl_pointer* p, uint32_t s,
                     wl_surface* surf, wl_fixed_t x, wl_fixed_t y)
{ static_cast<PinWindow*>(data)->inputHandler().onPointerEnter(p, s, surf, x, y); }
static void ptrLeave(void* data, wl_pointer* p, uint32_t s, wl_surface* surf)
{ static_cast<PinWindow*>(data)->inputHandler().onPointerLeave(p, s, surf); }
static void ptrMotion(void* data, wl_pointer* p, uint32_t t, wl_fixed_t x, wl_fixed_t y)
{ static_cast<PinWindow*>(data)->inputHandler().onPointerMotion(p, t, x, y); }
static void ptrButton(void* data, wl_pointer* p, uint32_t s, uint32_t t,
                      uint32_t btn, uint32_t st)
{ static_cast<PinWindow*>(data)->inputHandler().onPointerButton(p, s, t, btn, st); }
static void ptrAxis(void* data, wl_pointer* p, uint32_t t, uint32_t a, wl_fixed_t v)
{ static_cast<PinWindow*>(data)->inputHandler().onPointerAxis(p, t, a, v); }
static void ptrFrame(void*, wl_pointer*) {}
static void ptrAxisSrc(void*, wl_pointer*, uint32_t) {}
static void ptrAxisStop(void*, wl_pointer*, uint32_t, uint32_t) {}
static void ptrAxisDisc(void* data, wl_pointer* p, uint32_t a, int32_t d)
{ static_cast<PinWindow*>(data)->inputHandler().onPointerAxisDiscrete(p, a, d); }
static void ptrAxisV120(void*, wl_pointer*, uint32_t, int32_t) {}
static void ptrAxisRelDir(void*, wl_pointer*, uint32_t, uint32_t) {}

// ---------------------------------------------------------------------------
// Keyboard callbacks
// ---------------------------------------------------------------------------
static void kbdKeymap(void*, wl_keyboard*, uint32_t, int32_t, uint32_t) {}
static void kbdEnter(void*, wl_keyboard*, uint32_t, wl_surface*, wl_array*) {}
static void kbdLeave(void*, wl_keyboard*, uint32_t, wl_surface*) {}
static void kbdKey(void* data, wl_keyboard*, uint32_t, uint32_t,
                   uint32_t key, uint32_t state)
{
    if (state == WL_KEYBOARD_KEY_STATE_PRESSED && key == 1 /* ESC */)
        static_cast<PinWindow*>(data)->close();
}
static void kbdModifiers(void* data, wl_keyboard*, uint32_t, uint32_t m,
                         uint32_t, uint32_t, uint32_t)
{ static_cast<PinWindow*>(data)->inputHandler().onModifiers(m); }
static void kbdRepeat(void*, wl_keyboard*, int32_t, int32_t) {}

// ---- Listener tables ----
static const zwlr_layer_surface_v1_listener kLayerListener = { lscConfigure, lscClosed };
static const wl_pointer_listener            kPtrListener   = {
    ptrEnter, ptrLeave, ptrMotion, ptrButton, ptrAxis,
    ptrFrame, ptrAxisSrc, ptrAxisStop, ptrAxisDisc, ptrAxisV120, ptrAxisRelDir
};
static const wl_keyboard_listener           kKbdListener   = {
    kbdKeymap, kbdEnter, kbdLeave, kbdKey, kbdModifiers, kbdRepeat
};

// ===================================================================
// PinWindow
// ===================================================================

PinWindow::PinWindow(WaylandBackend& backend, const QImage& image, ID id)
    : backend_(backend), id_(id),
      image_(image.convertToFormat(QImage::Format_ARGB32_Premultiplied))
{
    input_ = std::make_unique<InputHandler>();
    // Compute initial size clamped to max 1920.
    QSize sz = image_.size();
    if (sz.width() > 1920 || sz.height() > 1920) {
        qreal r = qMin(1920.0 / sz.width(), 1920.0 / sz.height());
        sz *= r;
    }
    winW_ = sz.width();
    winH_ = sz.height();
    // Offset successive windows so they don't stack exactly.
    posX_ = 100 + static_cast<int>(id_ % 5) * 40;
    posY_ = 100 + static_cast<int>(id_ % 5) * 40;
}

PinWindow::~PinWindow() { close(); }

bool PinWindow::init()
{
    auto& g = backend_.globals();

    // Create wl_surface
    surface_ = wl_compositor_create_surface(g.compositor);
    if (!surface_) return false;

    // Create layer-shell surface
    layerSurface_ = zwlr_layer_shell_v1_get_layer_surface(
        g.layer_shell, surface_, nullptr,
        ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "pinimage");
    if (!layerSurface_) { wl_surface_destroy(surface_); surface_ = nullptr; return false; }
    zwlr_layer_surface_v1_add_listener(layerSurface_, &kLayerListener, this);

    zwlr_layer_surface_v1_set_anchor(layerSurface_,
                                     ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                     ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
    zwlr_layer_surface_v1_set_size(layerSurface_, winW_, winH_);
    zwlr_layer_surface_v1_set_keyboard_interactivity(
        layerSurface_, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND);
    zwlr_layer_surface_v1_set_margin(layerSurface_, posY_, 0, 0, posX_);

    wl_surface_commit(surface_);
    backend_.roundtrip(); // first configure

    // Create buffer
    buffer_ = std::make_unique<ShmBuffer>();
    if (!buffer_->init(g.shm, winW_, winH_)) return false;

    input_->setWindowSize(winW_, winH_);

    // Wire InputHandler callbacks
    // Per-window drag state (not static — each window tracks independently).
    auto dragAnchor = std::make_shared<QPoint>(0, 0);
    auto dragInit   = std::make_shared<bool>(false);

    input_->onDrag = [this, dragAnchor, dragInit](int cx, int cy) {
        if (!*dragInit) {
            *dragAnchor = input_->dragAnchor();
            *dragInit = true;
        }
        int tx = posX_ + cx - dragAnchor->x();
        int ty = posY_ + cy - dragAnchor->y();
        posX_ = tx; posY_ = ty;
        zwlr_layer_surface_v1_set_margin(layerSurface_, posY_, 0, 0, posX_);
        wl_surface_commit(surface_);
    };
    input_->onDragEnd = [dragInit]() { *dragInit = false; };
    input_->onZoomSteps = [this](int steps) {
        scale_ = std::max(0.1, std::min(scale_ + steps * 0.05, 10.0));
        redraw();
    };
    input_->onOpacitySteps = [this](int steps) {
        opacity_ = std::max(0.1, std::min(opacity_ - steps * 0.05, 1.0));
        redraw();
    };
    input_->onResize = [this](int dx, int dy, InputHandler::Edge) {
        double sd = std::max(std::abs(dx), std::abs(dy)) * 0.01;
        if (dx < 0 || dy < 0) sd = -sd;
        scale_ = std::max(0.1, std::min(scale_ + sd, 10.0));
        redraw();
    };
    input_->onClose = [this]() { close(); };

    // Initial render
    renderer_.render(image_, scale_, opacity_, *buffer_);
    wl_surface_attach(surface_, buffer_->buffer(), 0, 0);
    wl_surface_commit(surface_);
    backend_.roundtrip();

    qDebug() << "[PinWindow:" << id_ << "] created" << winW_ << "x" << winH_;
    return true;
}

void PinWindow::close()
{
    if (onClosed) onClosed();
    buffer_.reset();
    if (layerSurface_) { zwlr_layer_surface_v1_destroy(layerSurface_); layerSurface_ = nullptr; }
    if (surface_)      { wl_surface_destroy(surface_);           surface_      = nullptr; }
}

void PinWindow::setVisible(bool v)
{
    if (visible_ == v || !layerSurface_) return;
    visible_ = v;

    if (v) {
        zwlr_layer_surface_v1_set_margin(layerSurface_, posY_, 0, 0, posX_);
    } else {
        zwlr_layer_surface_v1_set_margin(layerSurface_, -99999, 0, 0, -99999);
    }
    wl_surface_commit(surface_);
}

void PinWindow::moveTo(int x, int y)
{
    posX_ = x; posY_ = y;
    if (layerSurface_) {
        zwlr_layer_surface_v1_set_margin(layerSurface_, posY_, 0, 0, posX_);
        wl_surface_commit(surface_);
    }
}

void PinWindow::setScale(double s)  { scale_   = std::max(0.1, std::min(s, 10.0)); redraw(); }
void PinWindow::setOpacity(double o) { opacity_ = std::max(0.1, std::min(o, 1.0));  redraw(); }

void PinWindow::redraw()
{
    if (!buffer_ || !surface_) return;
    auto& g = backend_.globals();
    QSize ns = image_.size() * scale_;
    int nw = std::max(1, ns.width());
    int nh = std::max(1, ns.height());
    if (nw != winW_ || nh != winH_) {
        winW_ = nw; winH_ = nh;
        zwlr_layer_surface_v1_set_size(layerSurface_, winW_, winH_);
    }
    buffer_->destroy();
    buffer_->init(g.shm, winW_, winH_);
    input_->setWindowSize(winW_, winH_);
    renderer_.render(image_, scale_, opacity_, *buffer_);
    wl_surface_attach(surface_, buffer_->buffer(), 0, 0);
    wl_surface_commit(surface_);
}

void PinWindow::commitPosition()
{
    if (surface_) wl_surface_commit(surface_);
}

void PinWindow::activate()
{
    active_ = true;
    // Bind pointer + keyboard to this window's handlers.
    auto& g = backend_.globals();
    if (!g.seat) return;

    wl_pointer* ptr = wl_seat_get_pointer(g.seat);
    if (ptr) {
        // Remove old listener and add new one pointing to this window.
        wl_pointer_add_listener(ptr, &kPtrListener, this);
    }
    wl_keyboard* kbd = wl_seat_get_keyboard(g.seat);
    if (kbd) {
        wl_keyboard_add_listener(kbd, &kKbdListener, this);
    }
}

void PinWindow::deactivate() { active_ = false; }

void PinWindow::resize(int w, int h)
{
    // Called from configure event (compositor-driven resize).
    if (w > 0) winW_ = w;
    if (h > 0) winH_ = h;
}
