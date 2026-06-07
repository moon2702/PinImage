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
 * @brief A single pinned image window.
 *
 * Owns its wl_surface, zwlr_layer_surface_v1, ShmBuffer, InputHandler,
 * and QtRenderer.  Created by PinManager; never instantiated directly.
 *
 * Positioning uses margin-based offsets from a TOP|LEFT anchor, which
 * allows free placement without relying on set_position (removed in
 * newer wlr-layer-shell versions).
 */
class PinWindow {
public:
    using ID = uint64_t;

    PinWindow(WaylandBackend& backend, const QImage& image, ID id);
    ~PinWindow();

    PinWindow(const PinWindow&) = delete;
    PinWindow& operator=(const PinWindow&) = delete;

    /** @brief Create Wayland surface, layer shell, buffer, and listen for events. */
    bool init();

    /** @brief Tear down the surface and buffer. */
    void close();

    /**
     * @brief Show or hide this pin.
     *
     * Hide moves the surface off-screen via large negative margins rather
     * than destroying the layer surface, avoiding configure races.
     */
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

    /** @brief Re-render the image into a fresh buffer and commit. */
    void redraw();

    /** @brief Commit position-only changes (no buffer re-attach). */
    void commitPosition();

    // ---- Accessors ----
    ID id()                       const { return id_; }
    InputHandler&  inputHandler() const { return *input_; }
    wl_surface*    surface()      const { return surface_; }

    /** @brief Called by the configure event when the compositor resizes us. */
    void resize(int w, int h);

    /** @brief Called by PinManager when this window is closed. */
    std::function<void()> onClosed;

private:
    WaylandBackend& backend_;
    ID              id_;
    QImage          image_;
    QtRenderer      renderer_;

    wl_surface*            surface_        = nullptr;
    zwlr_layer_surface_v1* layerSurface_   = nullptr;

    std::unique_ptr<ShmBuffer>   buffer_;
    std::unique_ptr<InputHandler> input_;

    int    winW_    = 0;
    int    winH_    = 0;
    int    posX_    = 100;
    int    posY_    = 100;
    double scale_   = 1.0;
    double opacity_ = 1.0;
    bool   visible_ = true;
};
