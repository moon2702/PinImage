#include "core/pin_manager.h"

#include <QDebug>
#include <QFileDialog>
#include <QImage>
#include <linux/input-event-codes.h>

#include "wayland/wayland_backend.h"
#include "hotkeys/keyboard_grabber.h"
#include "capture/clipboard_manager.h"

#define namespace shell_namespace
extern "C" {
#include "layer-shell-client-protocol.h"
}
#undef namespace

// ---------------------------------------------------------------------------
// Static global pointer/keyboard listeners — installed once by PinManager.
// Events are routed by looking up the PinWindow from the wl_surface.
// ---------------------------------------------------------------------------

static void pmPtrEnter(void* data, wl_pointer*, uint32_t,
                       wl_surface* surface, wl_fixed_t sx, wl_fixed_t sy)
{
    auto* mgr = static_cast<PinManager*>(data);
    auto* pw = mgr->findBySurface(surface);
    mgr->setActiveWindow(pw);  // pointer enter sets active window
    if (pw) pw->inputHandler().onPointerEnter(nullptr, 0, surface, sx, sy);
}
static void pmPtrLeave(void* data, wl_pointer*, uint32_t, wl_surface* surface)
{
    auto* mgr = static_cast<PinManager*>(data);
    if (auto* pw = mgr->findBySurface(surface))
        pw->inputHandler().onPointerLeave(nullptr, 0, surface);
}
static void pmPtrMotion(void* data, wl_pointer*, uint32_t, wl_fixed_t sx, wl_fixed_t sy)
{
    auto* mgr = static_cast<PinManager*>(data);
    if (auto* pw = mgr->activeWindow())
        pw->inputHandler().onPointerMotion(nullptr, 0, sx, sy);
}
static void pmPtrButton(void* data, wl_pointer*, uint32_t s, uint32_t t,
                        uint32_t b, uint32_t st)
{
    auto* mgr = static_cast<PinManager*>(data);
    if (auto* pw = mgr->activeWindow())
        pw->inputHandler().onPointerButton(nullptr, s, t, b, st);
}
static void pmPtrAxis(void* data, wl_pointer*, uint32_t t, uint32_t a, wl_fixed_t v)
{
    auto* mgr = static_cast<PinManager*>(data);
    if (auto* pw = mgr->activeWindow())
        pw->inputHandler().onPointerAxis(nullptr, t, a, v);
}
static void pmPtrFrame(void*, wl_pointer*) {}
static void pmPtrAxisSrc(void*, wl_pointer*, uint32_t) {}
static void pmPtrAxisStop(void*, wl_pointer*, uint32_t, uint32_t) {}
static void pmPtrAxisDisc(void* data, wl_pointer*, uint32_t a, int32_t d)
{
    auto* mgr = static_cast<PinManager*>(data);
    if (auto* pw = mgr->activeWindow())
        pw->inputHandler().onPointerAxisDiscrete(nullptr, a, d);
}
static void pmPtrAxisV120(void*, wl_pointer*, uint32_t, int32_t) {}
static void pmPtrAxisRelDir(void*, wl_pointer*, uint32_t, uint32_t) {}

static void pmKbdKeymap(void*, wl_keyboard*, uint32_t, int32_t, uint32_t) {}
static void pmKbdEnter(void* data, wl_keyboard*, uint32_t, wl_surface* s, wl_array*)
{
    auto* mgr = static_cast<PinManager*>(data);
    mgr->setActiveWindow(mgr->findBySurface(s));
    if (mgr->activeWindow() && mgr->grabber_)
        mgr->grabber_->onPinFocused();
}
static void pmKbdLeave(void* data, wl_keyboard*, uint32_t, wl_surface*)
{
    auto* mgr = static_cast<PinManager*>(data);
    mgr->setActiveWindow(nullptr);
    if (mgr->grabber_)
        mgr->grabber_->onAllPinsBlurred();
}
static void pmKbdKey(void* data, wl_keyboard*, uint32_t, uint32_t,
                     uint32_t key, uint32_t state)
{
    static_cast<PinManager*>(data)->handleKeyboardKey(key, state);
}
static void pmKbdModifiers(void* data, wl_keyboard*, uint32_t, uint32_t m,
                           uint32_t, uint32_t, uint32_t)
{
    auto* mgr = static_cast<PinManager*>(data);
    mgr->modsDepressed_ = m;
    if (auto* pw = mgr->activeWindow())
        pw->inputHandler().onModifiers(m);
}
static void pmKbdRepeat(void*, wl_keyboard*, int32_t, int32_t) {}

static const wl_pointer_listener  kPMPtrListener = {
    pmPtrEnter, pmPtrLeave, pmPtrMotion, pmPtrButton, pmPtrAxis,
    pmPtrFrame, pmPtrAxisSrc, pmPtrAxisStop, pmPtrAxisDisc,
    pmPtrAxisV120, pmPtrAxisRelDir
};
static const wl_keyboard_listener kPMKbdListener = {
    pmKbdKeymap, pmKbdEnter, pmKbdLeave, pmKbdKey,
    pmKbdModifiers, pmKbdRepeat
};
static const wl_seat_listener kPMSeatListener = {
    .capabilities = [](void* data, wl_seat* seat, uint32_t caps) {
        auto* mgr = static_cast<PinManager*>(data);
        if (caps & WL_SEAT_CAPABILITY_KEYBOARD) {
            wl_keyboard* k = wl_seat_get_keyboard(seat);
            wl_keyboard_add_listener(k, &kPMKbdListener, mgr);
        }
        if (caps & WL_SEAT_CAPABILITY_POINTER) {
            wl_pointer* p = wl_seat_get_pointer(seat);
            wl_pointer_add_listener(p, &kPMPtrListener, mgr);
        }
    },
    .name = [](void*, wl_seat*, const char* n) { qDebug() << "Seat:" << n; }
};

// ===================================================================
// PinManager
// ===================================================================

PinManager::PinManager(WaylandBackend& backend, QObject* parent)
    : QObject(parent), backend_(backend) {}

PinManager::~PinManager() { closeAll(); }

PinWindow::ID PinManager::createPin(const QImage& image)
{
    auto id = nextId_++;
    auto pw = std::make_unique<PinWindow>(backend_, image, id);

    pw->onClosed = [this, id]() {
        // Defer removal to avoid re-entrant erase during callback.
        QMetaObject::invokeMethod(this, [this, id]() { removePin(id); },
                                  Qt::QueuedConnection);
    };

    if (!pw->init()) {
        qWarning() << "PinWindow init failed:" << id;
        return 0;
    }

    surfaceMap_[pw->surface()] = pw.get();
    windows_.push_back(std::move(pw));
    qDebug() << "[PinManager] created pin" << id << "total:" << windows_.size();
    return id;
}

void PinManager::removePin(PinWindow::ID id)
{
    auto it = std::find_if(windows_.begin(), windows_.end(),
                           [id](auto& p) { return p->id() == id; });
    if (it == windows_.end()) return;

    surfaceMap_.remove((*it)->surface());
    if (activeWindow_ == it->get()) activeWindow_ = nullptr;
    (*it)->close();
    windows_.erase(it);
    qDebug() << "[PinManager] removed pin" << id << "remaining:" << windows_.size();
}

void PinManager::toggleAll()
{
    allVisible_ = !allVisible_;
    qDebug() << "[PinManager] toggleAll:" << (allVisible_ ? "show" : "hide");
    for (auto& pw : windows_) {
        pw->setVisible(allVisible_);
    }
    backend_.roundtrip();
}

void PinManager::closeAll()
{
    while (!windows_.empty())
        removePin(windows_.back()->id());
}

PinWindow* PinManager::findBySurface(wl_surface* s) const
{
    return surfaceMap_.value(s, nullptr);
}

void PinManager::bindInput()
{
    wl_seat* seat = backend_.globals().seat;
    if (!seat) { qWarning() << "No seat available!"; return; }
    wl_seat_add_listener(seat, &kPMSeatListener, this);
    backend_.roundtrip();
    qDebug() << "[PinManager] input bound.";
}

void PinManager::handleKeyboardKey(uint32_t key, uint32_t state)
{
    if (state != WL_KEYBOARD_KEY_STATE_PRESSED) return;

    bool ctrl = modsDepressed_ & 4;
    bool alt  = modsDepressed_ & 8;

    if (ctrl && alt && key == KEY_V) {
        pasteFromClipboard();
    } else if (ctrl && alt && key == KEY_O) {
        openFile();
    } else if (ctrl && alt && key == KEY_H) {
        toggleAll();
    } else if (ctrl && alt && key == KEY_W) {
        if (activeWindow_)
            removePin(activeWindow_->id());
    } else if (key == KEY_ESC) {
        if (activeWindow_)
            removePin(activeWindow_->id());
    }
}

void PinManager::pasteFromClipboard()
{
    if (!clipboard_) {
        qDebug() << "[PinManager] no clipboard manager";
        return;
    }
    clipboard_->requestImage([this](QImage img) {
        if (!img.isNull()) {
            createPin(img);
            qDebug() << "[PinManager] pasted from clipboard" << img.size();
        } else {
            qDebug() << "[PinManager] no image in clipboard";
        }
    });
}

void PinManager::debugDumpClipboard()
{
    if (clipboard_) {
        clipboard_->debugDump();
    } else {
        qDebug() << "[clip] no clipboard manager";
    }
}

void PinManager::openFile()
{
    QString path = QFileDialog::getOpenFileName(nullptr, "Open Image", QString(),
                                                "Images (*.png *.jpg *.jpeg *.bmp *.webp)");
    if (path.isEmpty()) return;
    QImage img(path);
    if (img.isNull()) { qWarning() << "Failed to load:" << path; return; }
    createPin(img);
    qDebug() << "[PinManager] opened:" << path;
}

void PinManager::screenshot()
{
    qDebug() << "[PinManager] screenshot not yet implemented";
}
