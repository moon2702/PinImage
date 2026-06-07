#include "hotkeys/keyboard_grabber.h"
#include "wayland/wayland_backend.h"
#include "wayland/shm_buffer.h"

#include <QDebug>
#include <cstring>

#define namespace shell_namespace
extern "C" {
#include "layer-shell-client-protocol.h"
}
#undef namespace

// ---------------------------------------------------------------------------
// Static callbacks
// ---------------------------------------------------------------------------
static void kgLayerConfigure(void* data, zwlr_layer_surface_v1* s,
                             uint32_t serial, uint32_t, uint32_t)
{
    Q_UNUSED(data)
    zwlr_layer_surface_v1_ack_configure(s, serial);
}

static void kgLayerClosed(void*, zwlr_layer_surface_v1*) {}

static const zwlr_layer_surface_v1_listener kgLayerListener = {
    kgLayerConfigure, kgLayerClosed
};

// ===================================================================
// KeyboardGrabber
// ===================================================================

KeyboardGrabber::KeyboardGrabber(WaylandBackend& backend, PinManager& pinMgr,
                                 QObject* parent)
    : QObject(parent), backend_(backend), pinMgr_(pinMgr) {}

KeyboardGrabber::~KeyboardGrabber()
{
    buffer_.reset();
    if (layerSurface_) zwlr_layer_surface_v1_destroy(layerSurface_);
    if (surface_)      wl_surface_destroy(surface_);
}

bool KeyboardGrabber::init()
{
    auto& g = backend_.globals();

    surface_ = wl_compositor_create_surface(g.compositor);
    if (!surface_) return false;

    layerSurface_ = zwlr_layer_shell_v1_get_layer_surface(
        g.layer_shell, surface_, nullptr,
        ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "pinimage-grabber");
    if (!layerSurface_) { wl_surface_destroy(surface_); surface_ = nullptr; return false; }

    zwlr_layer_surface_v1_add_listener(layerSurface_, &kgLayerListener, this);

    zwlr_layer_surface_v1_set_anchor(layerSurface_,
                                     ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                     ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
    zwlr_layer_surface_v1_set_size(layerSurface_, 1, 1);
    zwlr_layer_surface_v1_set_margin(layerSurface_, 0, 0, 0, 0);

    zwlr_layer_surface_v1_set_keyboard_interactivity(
        layerSurface_, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE);
    exclusive_ = true;

    // Commit first to trigger configure.
    wl_surface_commit(surface_);
    backend_.roundtrip();

    // Attach a 1x1 transparent buffer — required for surface to be "mapped"
    // and actually receive keyboard focus from the compositor.
    buffer_ = std::make_unique<ShmBuffer>();
    if (buffer_->init(g.shm, 1, 1)) {
        std::memset(buffer_->data(), 0, 4);  // transparent
        wl_surface_attach(surface_, buffer_->buffer(), 0, 0);
        wl_surface_commit(surface_);
        backend_.roundtrip();
    }

    qDebug() << "[KeyboardGrabber] ready (exclusive, 1x1, buffered)";
    return true;
}

void KeyboardGrabber::setExclusive(bool on)
{
    if (exclusive_ == on || !layerSurface_) return;
    exclusive_ = on;

    uint32_t mode = on ? ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE
                       : ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND;
    zwlr_layer_surface_v1_set_keyboard_interactivity(layerSurface_, mode);
    wl_surface_commit(surface_);
    backend_.roundtrip();

    qDebug() << "[KeyboardGrabber] exclusive:" << (on ? "ON" : "OFF");
}

void KeyboardGrabber::onPinFocused() {}
void KeyboardGrabber::onAllPinsBlurred() {}
