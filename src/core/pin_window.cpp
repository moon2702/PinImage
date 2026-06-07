#include "core/pin_window.h"

#include <QDebug>
#include "wayland/wayland_backend.h"
#include "wayland/shm_buffer.h"
#include "input/input_handler.h"
#include "render/qt_renderer.h"

#include "wayland/layer_shell_protocol.h"

// ---------------------------------------------------------------------------
// Layer surface callbacks (only used listener table)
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

static const zwlr_layer_surface_v1_listener kLayerListener = { lscConfigure, lscClosed };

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

void PinWindow::resize(int w, int h)
{
    // Called from configure event (compositor-driven resize).
    if (w > 0) winW_ = w;
    if (h > 0) winH_ = h;
}
