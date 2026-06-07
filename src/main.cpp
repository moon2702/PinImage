#include "app/application.h"
#include <QCommandLineParser>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// ---- Daemon helpers ----

static bool hasDaemonFlag(int argc, char* argv[])
{
    for (int i = 1; i < argc; ++i)
        if (strcmp(argv[i], "--daemon") == 0) return true;
    return false;
}

static void daemonize()
{
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); _exit(1); }
    if (pid > 0) _exit(0);
    if (setsid() < 0) { perror("setsid"); _exit(1); }
    pid = fork();
    if (pid < 0) { perror("fork2"); _exit(1); }
    if (pid > 0) _exit(0);
    umask(0);
    int fd = open("/dev/null", O_RDWR);
    if (fd >= 0) {
        dup2(fd, STDIN_FILENO);
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if (fd > 2) close(fd);
    }
}

// ---- Main ----

int main(int argc, char* argv[])
{
    if (hasDaemonFlag(argc, argv)) daemonize();

    PinImageApp app(argc, argv);

    QCommandLineParser parser;
    parser.setApplicationDescription("Pin images on top of the Wayland desktop.");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"daemon", "Run as background daemon (detach from terminal)."});
    parser.addPositionalArgument("image", "Image file(s) to pin.", "[image...]");
    parser.process(app);

    if (!app.initWayland()) return 1;
    app.initPinSystem(parser.positionalArguments());
    return app.run();
}
