#pragma once

#include <QObject>
#include <QTimer>
#include <atomic>
#include <functional>

/**
 * @brief Catches POSIX signals via a polling timer — no fd tricks.
 */
class SignalHandler : public QObject {
    Q_OBJECT
public:
    explicit SignalHandler(QObject* parent = nullptr);
    ~SignalHandler() override;

    std::function<void()> onQuit;

    // Set by C signal handler — polled by timer.
    static std::atomic<bool> quitRequested;

private slots:
    void poll();

private:
    QTimer* timer_;
    void install();
};
