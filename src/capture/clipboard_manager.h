#pragma once

#include <QObject>
#include <QImage>
#include <QByteArray>
#include <QHash>
#include <QStringList>
#include <memory>
#include <functional>

struct wl_data_device;
struct wl_data_offer;
class WaylandBackend;

/**
 * @brief Per-offer state tracked for each wl_data_offer the compositor
 *        sends us during clipboard selection.
 */
struct OfferState {
    wl_data_offer* offer = nullptr;
    QStringList mimeTypes;
};

/**
 * @brief Wayland clipboard access using our own wl_display connection.
 *
 * Qt's QClipboard uses a separate internal Wayland connection and cannot
 * access clipboard data when the application uses raw wl_surfaces.  This
 * class uses the same wl_display as our layer-shell surfaces, binding
 * wl_data_device directly on our seat.
 *
 * Data is received asynchronously: wl_data_offer::receive writes into a
 * pipe, and a QSocketNotifier accumulates the data until EOF.
 */
class ClipboardManager : public QObject {
    Q_OBJECT
public:
    explicit ClipboardManager(WaylandBackend& backend, QObject* parent = nullptr);
    ~ClipboardManager() override;

    /** @brief Bind wl_data_device on the seat and install listeners. */
    bool init();

    /**
     * @brief Request the current clipboard image asynchronously.
     *
     * If an image was already received and cached the callback fires
     * immediately; otherwise it is stored and invoked when the data
     * transfer completes.
     */
    void requestImage(std::function<void(QImage)> callback);

    /** @brief Synchronous check — is there a cached image? */
    bool hasPendingImage() const;

    /** @brief Log current state for debugging. */
    void debugDump() const;

    /** @brief Process a selection offer (called from static callback). */
    void receiveOffer(wl_data_offer* offer);

    /** @brief Per-offer state, written by static callbacks. */
    QHash<wl_data_offer*, OfferState> offers_;

private:
    WaylandBackend& backend_;
    wl_data_device* dataDevice_ = nullptr;
    QString         mimeType_;
    int             readFd_     = -1;
    QByteArray      buffer_;

    QImage cachedImage_;
    std::function<void(QImage)> pendingCallback_;
};
