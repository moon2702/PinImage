#include "daemon/signal_handler.h"
#include <QDebug>
#include <csignal>

std::atomic<bool> SignalHandler::quitRequested{false};

static SignalHandler* gHandler = nullptr;

extern "C" {
static void handlePosix(int) {
    SignalHandler::quitRequested = true;
}
}

SignalHandler::SignalHandler(QObject* parent) : QObject(parent)
{
    gHandler = this;
    install();

    timer_ = new QTimer(this);
    timer_->setInterval(200);
    connect(timer_, &QTimer::timeout, this, &SignalHandler::poll);
    timer_->start();
}

SignalHandler::~SignalHandler()
{
    timer_->stop();
    gHandler = nullptr;
    // Restore default handlers.
    signal(SIGINT,  SIG_DFL);
    signal(SIGTERM, SIG_DFL);
}

void SignalHandler::install()
{
    struct sigaction sa{};
    sa.sa_handler = handlePosix;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGINT,  &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
}

void SignalHandler::poll()
{
    if (quitRequested.load()) {
        timer_->stop();
        qDebug() << "SignalHandler: quit signal received.";
        if (onQuit) onQuit();
    }
}
