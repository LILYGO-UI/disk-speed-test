// Process fixture for UsbMount. It never accesses a disk or invokes polkit.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <termios.h>
#include <unistd.h>

static std::string read_line(int tty)
{
    char line[256];
    const auto count = ::read(tty, line, sizeof(line));
    return count > 0 ? std::string(line, count) : std::string{};
}

int main(int argc, char **argv)
{
    assert(argc == 4 && std::strcmp(argv[1], "mount") == 0 && std::strcmp(argv[2], "--block-device") == 0);
    const std::string device = argv[3];
    if (device == "/dev/test-allowed") return 0;
    if (device == "/dev/test-denied") {
        std::fputs("Error mounting: org.freedesktop.UDisks2.Error.NotAuthorized: denied\n", stderr);
        return 1;
    }
    const int tty = ::open("/dev/tty", O_RDWR);
    assert(tty >= 0 && ::isatty(tty));
    termios saved{};
    assert(::tcgetattr(tty, &saved) == 0 && (saved.c_lflag & ECHO));
    if (device == "/dev/test-choice") {
        ::dprintf(tty, " 1.  Example admin\n 2.  Other admin\nChoose identity to authenticate as (1-2): ");
        if (read_line(tty) != "2\n") return 1;
    }
    termios masked = saved;
    masked.c_lflag &= ~(ECHO | ECHONL | ECHOK | ECHOE);
    ::dprintf(tty, "\x1b[1;31mAuthenticating as: Example admin\x1b[0m\nPassword: ");
    assert(::tcsetattr(tty, TCSAFLUSH, &masked) == 0);
    const bool ok = read_line(tty) == "fixture-response\n";
    assert(::tcsetattr(tty, TCSAFLUSH, &saved) == 0);
    if (!ok)
        std::fputs(
            "==== AUTHENTICATION FAILED ====\norg.freedesktop.UDisks2.Error.NotAuthorized: authentication failed\n",
            stderr);
    ::close(tty);
    return ok ? 0 : 1;
}
