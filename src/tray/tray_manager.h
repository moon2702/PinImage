#pragma once

#include <QObject>
#include <QSystemTrayIcon>
#include <QMenu>
#include <memory>

class PinManager;

/**
 * @brief System tray icon with context menu.
 *
 * Creates a small "pin" icon programmatically (no resource files needed)
 * and provides: New Pin from clipboard, Show/Hide All, Quit.
 */
class TrayManager : public QObject {
    Q_OBJECT
public:
    explicit TrayManager(PinManager& pinMgr, QObject* parent = nullptr);
    ~TrayManager() override;

    void show();

private:
    PinManager& pinMgr_;
    QSystemTrayIcon* trayIcon_;
    QMenu* contextMenu_;

    QIcon makeIcon() const;
};
