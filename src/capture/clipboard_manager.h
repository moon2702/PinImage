#pragma once

#include <QObject>
#include <QImage>
#include <QByteArray>
#include <memory>
#include <functional>

struct wl_data_device;
struct wl_data_offer;
class WaylandBackend;

/**
 * @brief Wayland clipboard via our own wl_display connection.
 *
 * Qt's QClipboard uses a separate internal Wayland connection and cannot
 * access clipboard data when we use raw wl_surfaces. This class uses the
 * same connection as our layer-shell surfaces, ensuring data is available.
 */
class ClipboardManager : public QObject {
    Q_OBJECT
public:
    explicit ClipboardManager(WaylandBackend& backend, QObject* parent = nullptr);
    ~ClipboardManager() override;

    bool init();

    /// Request the current clipboard image. If available, the callback
    /// is invoked with the image; otherwise with a null QImage.
    /// The read happens asynchronously through the Wayland event loop.
    void requestImage(std::function<void(QImage)> callback);

    /// Synchronous check: is there an image offer pending?
    bool hasPendingImage() const;

    /// Debug dump of current state.
    void debugDump() const;

    // Called from static callback — must be public.
    void receiveOffer(wl_data_offer* offer);

private:
    WaylandBackend& backend_;
    wl_data_device* dataDevice_    = nullptr;
    QString         mimeType_;
    int             readFd_        = -1;
    QByteArray      buffer_;

    QImage cachedImage_;
    std::function<void(QImage)> pendingCallback_;
};
