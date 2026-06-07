#include "wayland/wayland_backend.h"

#include <QDebug>
#include <QSocketNotifier>
#include <unistd.h>

WaylandBackend::WaylandBackend(QObject* parent)
    : QObject(parent) {}

WaylandBackend::~WaylandBackend()
{
    if (globals_.layer_shell)
        zwlr_layer_shell_v1_destroy(globals_.layer_shell);
    if (globals_.data_device_manager)
        wl_data_device_manager_destroy(globals_.data_device_manager);
    if (globals_.seat)
        wl_seat_destroy(globals_.seat);
    if (globals_.shm)
        wl_shm_destroy(globals_.shm);
    if (globals_.compositor)
        wl_compositor_destroy(globals_.compositor);
    if (registry_)
        wl_registry_destroy(registry_);
    if (display_)
        wl_display_disconnect(display_);
}

bool WaylandBackend::init()
{
    display_ = wl_display_connect(nullptr);
    if (!display_) {
        qCritical() << "Failed to connect to Wayland display."
                     << "Is WAYLAND_DISPLAY set?";
        return false;
    }

    registry_ = wl_display_get_registry(display_);
    wl_registry_add_listener(registry_, &registryListener, this);

    // Perform a blocking roundtrip so globals are bound.
    wl_display_roundtrip(display_);

    // Verify mandatory globals.
    if (!globals_.compositor) {
        qCritical() << "wl_compositor not available";
        return false;
    }
    if (!globals_.shm) {
        qCritical() << "wl_shm not available";
        return false;
    }
    if (!globals_.layer_shell) {
        qCritical() << "zwlr_layer_shell_v1 not available."
                     << "This compositor may not support wlr-layer-shell.";
        return false;
    }

    // Set up non-blocking event dispatch via Qt event loop.
    int fd = wl_display_get_fd(display_);
    auto* notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this]() {
        readAndDispatch();
    });

    qDebug() << "Wayland connected:" << compositorName_;
    emit connected();
    return true;
}

void WaylandBackend::readAndDispatch()
{
    // This is the QSocketNotifier path — safe prepare_read + read + dispatch.
    while (wl_display_prepare_read(display_) != 0) {
        wl_display_dispatch_pending(display_);
    }
    wl_display_read_events(display_);
    wl_display_dispatch_pending(display_);
    wl_display_flush(display_);
}

void WaylandBackend::dispatch()
{
    // Lightweight: only dispatch already-pending events.
    // Safe to call after roundtrip() without prepare_read conflict.
    wl_display_dispatch_pending(display_);
    wl_display_flush(display_);
}

void WaylandBackend::roundtrip()
{
    wl_display_roundtrip(display_);
}

// ---- Registry callbacks (static) ----

const wl_registry_listener WaylandBackend::registryListener = {
    .global = WaylandBackend::registryGlobal,
    .global_remove = WaylandBackend::registryGlobalRemove,
};

void WaylandBackend::registryGlobal(void* data, wl_registry* registry,
                                    uint32_t name, const char* interface,
                                    uint32_t version)
{
    auto* self = static_cast<WaylandBackend*>(data);
    QString iface(interface);

    if (iface == QStringLiteral("wl_compositor")) {
        self->globals_.compositor = static_cast<wl_compositor*>(
            wl_registry_bind(registry, name, &wl_compositor_interface, 4));
    } else if (iface == QStringLiteral("wl_shm")) {
        self->globals_.shm = static_cast<wl_shm*>(
            wl_registry_bind(registry, name, &wl_shm_interface, 1));
    } else if (iface == QStringLiteral("wl_seat")) {
        self->globals_.seat = static_cast<wl_seat*>(
            wl_registry_bind(registry, name, &wl_seat_interface, 7));
    } else if (iface == QStringLiteral("zwlr_layer_shell_v1")) {
        self->globals_.layer_shell = static_cast<zwlr_layer_shell_v1*>(
            wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, 4));
    } else if (iface == QStringLiteral("wl_data_device_manager")) {
        self->globals_.data_device_manager = static_cast<wl_data_device_manager*>(
            wl_registry_bind(registry, name, &wl_data_device_manager_interface, 3));
    }
}

void WaylandBackend::registryGlobalRemove(void* data, wl_registry* registry,
                                          uint32_t name)
{
    Q_UNUSED(data)
    Q_UNUSED(registry)
    Q_UNUSED(name)
    // Globals are not expected to be removed during the lifetime of our app.
    qWarning() << "Global removed:" << name;
}
