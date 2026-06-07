#pragma once

#include <QObject>
#include <QSystemTrayIcon>
#include <QMenu>
#include <memory>

class PinManager;

/**
 * @brief System tray icon with context menu for the application.
 *
 * Creates a small "pushpin" icon programmatically (no resource files).
 * Provides quick actions: paste from clipboard, show/hide all pins, quit.
 */
class TrayManager : public QObject {
    Q_OBJECT
public:
    explicit TrayManager(PinManager& pinMgr, QObject* parent = nullptr);
    ~TrayManager() override;

    /** @brief Make the tray icon visible. */
    void show();

private:
    /** @brief Generate a 22×22 pushpin icon with QPainter. */
    QIcon makeIcon() const;

    PinManager& pinMgr_;
    QSystemTrayIcon* trayIcon_;
    QMenu* contextMenu_;
};
