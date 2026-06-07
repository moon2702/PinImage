#include "tray/tray_manager.h"
#include "core/pin_manager.h"

#include <QApplication>
#include <QPainter>
#include <QPixmap>
#include <QDebug>

TrayManager::TrayManager(PinManager& pinMgr, QObject* parent)
    : QObject(parent), pinMgr_(pinMgr)
{
    trayIcon_ = new QSystemTrayIcon(this);
    trayIcon_->setIcon(makeIcon());
    trayIcon_->setToolTip("PinImage");

    contextMenu_ = new QMenu();
    auto* pasteAct = contextMenu_->addAction("New Pin (Clipboard)");
    auto* toggleAct = contextMenu_->addAction("Show/Hide All");
    contextMenu_->addSeparator();
    auto* debugAct = contextMenu_->addAction("Debug: Dump Clipboard");
    contextMenu_->addSeparator();
    auto* quitAct = contextMenu_->addAction("Quit");

    connect(pasteAct, &QAction::triggered, [this]() {
        pinMgr_.pasteFromClipboard();
    });
    connect(toggleAct, &QAction::triggered, [this]() {
        pinMgr_.toggleAll();
    });
    connect(debugAct, &QAction::triggered, [this]() {
        pinMgr_.debugDumpClipboard();
    });

    connect(quitAct, &QAction::triggered, qApp, &QApplication::quit);

    trayIcon_->setContextMenu(contextMenu_);

    // Double-click on tray icon = paste from clipboard
    connect(trayIcon_, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::DoubleClick) {
                    pinMgr_.pasteFromClipboard();
                }
            });
}

TrayManager::~TrayManager() = default;

void TrayManager::show()
{
    trayIcon_->show();
    qDebug() << "Tray icon shown.";
}

QIcon TrayManager::makeIcon() const
{
    QPixmap pm(22, 22);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    // Draw a simple pushpin shape
    p.setBrush(QColor(220, 60, 60));
    p.setPen(Qt::NoPen);

    // Pin head (circle)
    p.drawEllipse(QPointF(11, 6), 5, 5);

    // Pin body (line)
    p.setPen(QPen(QColor(220, 60, 60), 2));
    p.drawLine(QPointF(11, 10), QPointF(11, 18));

    // Pin point
    p.drawLine(QPointF(11, 17), QPointF(9, 20));
    p.drawLine(QPointF(11, 17), QPointF(13, 20));

    p.end();
    return QIcon(pm);
}
