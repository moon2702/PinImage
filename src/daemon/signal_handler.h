#pragma once

#include <QObject>
#include <QTimer>
#include <atomic>
#include <functional>

/**
 * @brief Catches POSIX signals (SIGINT, SIGTERM) via a polling timer.
 *
 * Uses std::atomic<bool> set by the C signal handler and polled every
 * 200 ms by a QTimer.  Avoids the self-pipe trick and its associated
 * fd lifecycle issues.
 *
 * Must be constructed before app.exec() and must outlive the event loop.
 */
class SignalHandler : public QObject {
    Q_OBJECT
public:
    explicit SignalHandler(QObject* parent = nullptr);
    ~SignalHandler() override;

    /** @brief Called when SIGINT or SIGTERM is received.  Set by owner. */
    std::function<void()> onQuit;

    /** @brief Set to true by the C signal handler, polled by the timer. */
    static std::atomic<bool> quitRequested;

private slots:
    void poll();

private:
    QTimer* timer_;
    void install();
};
