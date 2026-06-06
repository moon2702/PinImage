#pragma once

extern "C" {
#include <wayland-client.h>
}
// layer-shell uses 'namespace' as a parameter name — rename for C++.
#define namespace shell_namespace
extern "C" {
#include "layer-shell-client-protocol.h"
}
#undef namespace

#include <QObject>
#include <QString>
#include <functional>

struct WaylandGlobals {
    wl_compositor* compositor = nullptr;
    wl_shm* shm = nullptr;
    wl_seat* seat = nullptr;
    zwlr_layer_shell_v1* layer_shell = nullptr;
    wl_data_device_manager* data_device_manager = nullptr;
};

/**
 * @brief Manages the Wayland display connection and provides access
 *        to core protocol objects.
 *
 * Owns the wl_display connection and all bound globals. A single instance
 * is shared across the application lifetime.
 */
class WaylandBackend : public QObject {
    Q_OBJECT
public:
    explicit WaylandBackend(QObject* parent = nullptr);
    ~WaylandBackend() override;

    /// Connect to the Wayland compositor and bind all required globals.
    /// @return false if the connection fails or mandatory globals are missing.
    bool init();

    /// Process pending events (non-blocking).
    void dispatch();

    /// Block until all pending requests are processed by the compositor.
    void roundtrip();

    /// @return shared Wayland globals (non-owning pointers).
    const WaylandGlobals& globals() const { return globals_; }

    /// Readable name of the compositor.
    QString compositorName() const { return compositorName_; }

signals:
    void connected();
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
