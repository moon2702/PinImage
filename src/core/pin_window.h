#pragma once

#include <QImage>
#include <QPoint>
#include <QSize>
#include <functional>
#include <memory>

struct wl_surface;
struct zwlr_layer_surface_v1;
struct wl_shm;
class WaylandBackend;
class ShmBuffer;

#include "input/input_handler.h"
#include "render/qt_renderer.h"

/**
 * @brief A single pinned image window — owns its Wayland surface, buffer,
 *        renderer, and input handler.
 */
class PinWindow {
public:
    using ID = uint64_t;

    PinWindow(WaylandBackend& backend, const QImage& image, ID id);
    ~PinWindow();

    PinWindow(const PinWindow&) = delete;
    PinWindow& operator=(const PinWindow&) = delete;

    // ---- Lifecycle ----
    bool init();
    void close();
    void setVisible(bool v);
    bool isVisible() const { return visible_; }

    // ---- Geometry ----
    void moveTo(int x, int y);
    void setScale(double scale);
    void setOpacity(double opacity);
    QPoint position() const { return {posX_, posY_}; }
    QSize  size()     const { return {winW_, winH_}; }
    double scale()    const { return scale_; }
    double opacity()  const { return opacity_; }

    // ---- Redraw ----
    void redraw();
    void commitPosition();

    // ---- Accessors ----
    ID id()                           const { return id_; }
    InputHandler&  inputHandler()     const { return *input_; }
    wl_surface*    surface()          const { return surface_; }

    // Called by PinManager when this window becomes "active" (for keyboard).
    void activate();
    void deactivate();

    // Called from configure event when compositor resizes us.
    void resize(int w, int h);

    // Callbacks
    std::function<void()> onClosed;

private:
    WaylandBackend& backend_;
    ID              id_;
    QImage          image_;
    QtRenderer      renderer_;

    // Wayland
    wl_surface*            surface_        = nullptr;
    zwlr_layer_surface_v1* layerSurface_   = nullptr;

    // Buffer
    std::unique_ptr<ShmBuffer> buffer_;

    // Input
    std::unique_ptr<InputHandler> input_;

    // State
    int    winW_    = 0;
    int    winH_    = 0;
    int    posX_    = 100;
    int    posY_    = 100;
    double scale_   = 1.0;
    double opacity_ = 1.0;
    bool   active_     = false;
    bool   visible_    = true;
};
