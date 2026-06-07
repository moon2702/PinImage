#include "capture/clipboard_manager.h"
#include "wayland/wayland_backend.h"

#include <QDebug>
#include <QSocketNotifier>
#include <QUrl>
#include <unistd.h>
#include <cstring>
#include <fcntl.h>

// ---------------------------------------------------------------------------
// Per-offer state
// ---------------------------------------------------------------------------
struct OfferState {
    wl_data_offer* offer = nullptr;
    QStringList mimeTypes;
};

static QHash<wl_data_offer*, OfferState> gOffers;

// ---------------------------------------------------------------------------
// wl_data_offer listener
// ---------------------------------------------------------------------------
static void offerOffer(void* data, wl_data_offer* offer, const char* type)
{
    Q_UNUSED(data)
    gOffers[offer].mimeTypes.append(QString::fromUtf8(type));
    qDebug() << "[clip] offer mime:" << type;
}

static const wl_data_offer_listener kOfferListener = { .offer = offerOffer };

// ---------------------------------------------------------------------------
// wl_data_device listener
// ---------------------------------------------------------------------------
static void cdmDataOffer(void* data, wl_data_device*, wl_data_offer* offer)
{
    Q_UNUSED(data)
    gOffers[offer].offer = offer;
    wl_data_offer_add_listener(offer, &kOfferListener, nullptr);
}

static void cdmSelection(void* data, wl_data_device*, wl_data_offer* offer)
{
    auto* mgr = static_cast<ClipboardManager*>(data);
    qDebug() << "[clip] selection, offer:" << (void*)offer;
    if (offer) mgr->receiveOffer(offer);
}

static const wl_data_device_listener kDataDeviceListener = {
    .data_offer = cdmDataOffer,
    .selection  = cdmSelection,
};

// ===================================================================
// ClipboardManager
// ===================================================================

ClipboardManager::ClipboardManager(WaylandBackend& backend, QObject* parent)
    : QObject(parent), backend_(backend) {}

ClipboardManager::~ClipboardManager()
{
    if (readFd_ >= 0) ::close(readFd_);
    if (dataDevice_) wl_data_device_destroy(dataDevice_);
}

bool ClipboardManager::init()
{
    auto& g = backend_.globals();
    if (!g.data_device_manager || !g.seat) {
        qWarning() << "[clip] no data_device_manager or seat";
        return false;
    }
    dataDevice_ = wl_data_device_manager_get_data_device(g.data_device_manager, g.seat);
    if (!dataDevice_) return false;
    wl_data_device_add_listener(dataDevice_, &kDataDeviceListener, this);
    backend_.roundtrip();
    qDebug() << "[clip] initialized";
    return true;
}

bool ClipboardManager::hasPendingImage() const
{
    return !cachedImage_.isNull();
}

void ClipboardManager::receiveOffer(wl_data_offer* offer)
{
    if (!gOffers.contains(offer)) return;

    const auto& mimes = gOffers[offer].mimeTypes;
    qDebug() << "[clip] selection mimes:" << mimes;

    QString chosen;
    for (const auto& m : {"image/png", "image/jpeg", "image/bmp", "image/webp"}) {
        if (mimes.contains(QLatin1String(m))) { chosen = QLatin1String(m); break; }
    }
    if (chosen.isEmpty() && mimes.contains("text/uri-list")) {
        chosen = "text/uri-list";
    }
    if (chosen.isEmpty()) {
        qDebug() << "[clip] no supported format";
        return;
    }

    qDebug() << "[clip] requesting:" << chosen;
    mimeType_ = chosen;

    // Create pipe for async read.
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC | O_NONBLOCK) < 0) {
        qWarning() << "[clip] pipe failed";
        return;
    }

    readFd_ = fds[0];
    wl_data_offer_receive(offer, chosen.toUtf8().constData(), fds[1]);
    ::close(fds[1]); // write end

    // Flush the receive request.
    backend_.roundtrip();

    // Set up QSocketNotifier to read data asynchronously.
    buffer_.clear();
    auto* notifier = new QSocketNotifier(readFd_, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this, notifier]() {
        char tmp[8192];
        ssize_t n = ::read(readFd_, tmp, sizeof(tmp));
        if (n > 0) {
            buffer_.append(tmp, static_cast<int>(n));
        } else if (n == 0) {
            // EOF — transfer complete.
            notifier->deleteLater();
            ::close(readFd_);
            readFd_ = -1;

            qDebug() << "[clip] transfer complete:" << buffer_.size() << "bytes";

            if (mimeType_ == "text/uri-list") {
                QString text = QString::fromUtf8(buffer_).trimmed();
                for (const auto& line : text.split('\n')) {
                    QUrl url(line.trimmed());
                    if (url.isLocalFile()) {
                        cachedImage_ = QImage(url.toLocalFile());
                        if (!cachedImage_.isNull()) {
                            qDebug() << "[clip] loaded URI:" << url.toLocalFile();
                            break;
                        }
                    }
                }
            } else {
                cachedImage_ = QImage::fromData(buffer_,
                    mimeType_.mid(6).toUtf8().constData());
                qDebug() << "[clip] decoded:" << cachedImage_.size();
            }

            if (pendingCallback_) {
                pendingCallback_(cachedImage_);
                pendingCallback_ = nullptr;
            }
        } else if (n < 0 && errno != EAGAIN) {
            qWarning() << "[clip] read error:" << strerror(errno);
            notifier->deleteLater();
            ::close(readFd_);
            readFd_ = -1;
        }
    });
}

void ClipboardManager::requestImage(std::function<void(QImage)> callback)
{
    if (!cachedImage_.isNull()) {
        callback(cachedImage_);
    } else {
        pendingCallback_ = std::move(callback);
        backend_.roundtrip();
        // If the selection already arrived and was processed, cachedImage_ is set.
        if (!cachedImage_.isNull() && pendingCallback_) {
            pendingCallback_(cachedImage_);
            pendingCallback_ = nullptr;
        }
    }
}

void ClipboardManager::debugDump() const
{
    qDebug() << "[clip] dataDevice:" << (dataDevice_ ? "yes" : "no")
             << "cachedImage:" << (cachedImage_.isNull() ? "null" : "valid")
             << cachedImage_.size()
             << "tracked offers:" << gOffers.size();
}
