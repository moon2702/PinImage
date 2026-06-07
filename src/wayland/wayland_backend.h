#pragma once

extern "C" {
#include <wayland-client.h>
}
#include "wayland/layer_shell_protocol.h"

#include <QObject>
#include <QString>
#include <functional>

/**
 * @brief Non-owning collection of core Wayland protocol globals.
 *
 * Populated during wl_registry enumeration.  Every pointer is non-owning;
 * the WaylandBackend that binds them is responsible for destruction.
 */
struct WaylandGlobals {
    wl_compositor* compositor = nullptr;
    wl_shm* shm = nullptr;
    wl_seat* seat = nullptr;
    zwlr_layer_shell_v1* layer_shell = nullptr;
    wl_data_device_manager* data_device_manager = nullptr;
};

/**
 * @brief Owns the Wayland display connection and all bound protocol globals.
 *
 * A single instance lives for the entire application lifetime.  It installs
 * a QSocketNotifier on the display fd so that readAndDispatch() is called
 * automatically by the Qt event loop.
 *
 * Thread-safety: all methods must be called from the main (Qt) thread.
 */
class WaylandBackend : public QObject {
    Q_OBJECT
public:
    explicit WaylandBackend(QObject* parent = nullptr);
    ~WaylandBackend() override;

    /**
     * @brief Connect to the compositor and bind mandatory globals.
     * @return false if WAYLAND_DISPLAY is unset, the socket fails, or a
     *         required global (compositor, shm, layer_shell) is missing.
     */
    bool init();

    /**
     * @brief Dispatch already-pending events without calling prepare_read.
     *
     * Safe to call after roundtrip().  Does NOT read new data from the
     * socket — only dispatches what has already been buffered.
     */
    void dispatch();

    /**
     * @brief Read new data from the socket and dispatch all events.
     *
     * Contains the prepare_read / read_events / dispatch_pending sequence.
     * Installed as the QSocketNotifier callback.  Must NOT be called while
     * a synchronous roundtrip() is in progress on the same thread.
     */
    void readAndDispatch();

    /**
     * @brief Block the calling thread until the compositor has processed
     *        all outstanding requests and sent back every reply / event.
     *
     * Uses wl_display_roundtrip internally.  Safe to call during
     * synchronous initialisation (before the event loop starts).
     */
    void roundtrip();

    /** @return Shared Wayland protocol globals (non-owning pointers). */
    const WaylandGlobals& globals() const { return globals_; }

    /** @return Human-readable compositor name (e.g. "KWin", "Hyprland"). */
    QString compositorName() const { return compositorName_; }

signals:
    /** Emitted after init() succeeds and the QSocketNotifier is installed. */
    void connected();
    /** Emitted when the wl_display connection is torn down. */
    void disconnected();

private:
    static void registryGlobal(void* data, wl_registry* registry,
                               uint32_t name, const char* interface,
                               uint32_t version);
    static void registryGlobalRemove(void* data, wl_registry* registry,
                                     uint32_t name);

    static const wl_registry_listener registryListener;

    wl_display* display_ = nullptr;
    wl_registry* registry_ = nullptr;
    WaylandGlobals globals_;
    QString compositorName_;
};
