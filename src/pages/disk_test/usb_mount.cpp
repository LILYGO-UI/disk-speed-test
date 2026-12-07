#include "usb_mount.hpp"
#include "storage_targets.hpp"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#if defined(__linux__) && !defined(DISK_TEST_UDISKSCTL)
#define DISK_TEST_UDISKSCTL "/usr/bin/udisksctl"
#endif

namespace disk_test {
namespace {
// The polkit text listener may split its ANSI color sequences across reads.
std::string display_text(std::string_view raw)
{
    std::string text;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const unsigned char c = raw[i];
        if (c == 0x1b && raw.substr(i, 2) == "\x1b[") {
            i += 2;
            while (i < raw.size() && (raw[i] < '@' || raw[i] > '~')) ++i;
        } else if (c == '\n' || (c >= ' ' && c != 0x7f)) {
            text += raw[i];
        }
    }
    return text;
}

std::string mount_error(const std::string &output)
{
    if (output.find("NotAuthorizedDismissed") != output.npos ||
        output.find("==== AUTHENTICATION CANCELED ====") != output.npos)
        return "USB mount authorization was cancelled.";
    if (output.find("==== AUTHENTICATION FAILED ====") != output.npos)
        return "Authentication failed. Tap Mount USB to try again.";
    if (output.find("NotAuthorizedCanObtain") != output.npos)
        return "USB mount needs authorization. Check that the system polkit authentication service is available.";
    if (output.find("NotAuthorized") != output.npos)
        return "System policy denied USB mount authorization for this account.";
    const auto end = output.find_last_not_of(" \r\n");
    if (end == output.npos) return "USB mount failed. Check the filesystem and system mount policy.";
    const auto line = output.rfind('\n', end) + 1;
    return output.substr(line, end + 1 - line);
}
}  // namespace

UsbMount::~UsbMount()
{
    cancel();
}

void UsbMount::close_terminal()
{
    if (terminal_ >= 0) ::close(terminal_);
    terminal_ = -1;
    input_    = MountInput::none;
    output_.clear();
    prompt_.clear();
}

void UsbMount::cancel()
{
    if (pending()) {
        pid_t done;
        do {
            done = ::waitpid(child_, nullptr, WNOHANG);
        } while (done < 0 && errno == EINTR);
        if (done == 0) {
            ::kill(child_, SIGKILL);
            while (::waitpid(child_, nullptr, 0) < 0 && errno == EINTR) {
            }
        }
        child_ = -1;
    }
    close_terminal();
}

std::string UsbMount::start(const StorageTarget &target)
{
    if (pending() || target.state != TargetState::unmounted || target.device.empty())
        return "Select an unmounted USB filesystem.";
#ifdef DISK_TEST_UDISKSCTL
    terminal_         = ::posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    int error         = 0;
    const char *slave = nullptr;
    if (terminal_ < 0 || ::grantpt(terminal_) < 0 || ::unlockpt(terminal_) < 0 || !(slave = ::ptsname(terminal_))) {
        error = errno;
        close_terminal();
        return std::string("Could not open the USB authorization terminal: ") + std::strerror(error);
    }

    // polkit's text listener opens /dev/tty, independently of stdin. Give only
    // this ordinary-user mount client a controlling terminal, including on BSD.
    const char *args[] = {"udisksctl", "mount", "--block-device", target.device.c_str(), nullptr};
    const pid_t child  = ::fork();
    if (child < 0) {
        error = errno;
        close_terminal();
        return std::string("Could not start UDisks: ") + std::strerror(error);
    }
    if (child == 0) {
        if (::setsid() < 0) ::_exit(125);
        const int tty  = ::open(slave, O_RDWR | O_NOCTTY);
        const int sink = ::open("/dev/null", O_WRONLY);
        if (tty < 0 || sink < 0 || ::ioctl(tty, TIOCSCTTY, 0) < 0 || ::dup2(tty, STDIN_FILENO) < 0 ||
            ::dup2(tty, STDERR_FILENO) < 0 || ::dup2(sink, STDOUT_FILENO) < 0)
            ::_exit(125);
        if (tty > STDERR_FILENO) ::close(tty);
        if (sink > STDERR_FILENO) ::close(sink);
        if (terminal_ > STDERR_FILENO) ::close(terminal_);
        ::execv(DISK_TEST_UDISKSCTL, const_cast<char *const *>(args));
        ::_exit(errno == ENOENT ? 127 : 126);
    }
    child_ = child;
    // A desktop agent can also be handling the challenge in another window.
    deadline_ = std::chrono::steady_clock::now() + std::chrono::minutes(2);
    return {};
#else
    return "Mount this volume with the system disk utility.";
#endif
}

MountInput UsbMount::terminal_input() const
{
    termios mode{};
    if (output_.empty() || ::tcgetattr(terminal_, &mode) != 0) return MountInput::none;
    if (!(mode.c_lflag & (ECHO | ECHONL))) return MountInput::secret;
    // The only response the polkit text listener requests with echo on is a
    // numeric choice between identities. Never send a password in this mode.
    const auto last_line = std::string_view(output_).substr(output_.rfind('\n') + 1);
    if (last_line.find("Choose identity to authenticate as (") == 0 && last_line.find("):") != last_line.npos)
        return MountInput::identity;
    return MountInput::none;
}

bool UsbMount::respond(std::string_view answer)
{
    if (!pending() || input_ == MountInput::none || input_ != terminal_input() || answer.size() > 2048) return false;
    if (std::any_of(answer.begin(), answer.end(), [](unsigned char c) { return c < ' ' || c == 0x7f; })) return false;
    if (input_ == MountInput::identity && (answer.empty() || answer.find_first_not_of("0123456789") != answer.npos))
        return false;
    char newline = '\n';
    iovec line[] = {{const_cast<char *>(answer.data()), answer.size()}, {&newline, 1}};
    ssize_t n;
    do {
        n = ::writev(terminal_, line, 2);
    } while (n < 0 && errno == EINTR);
    if (n != static_cast<ssize_t>(answer.size() + 1)) return false;
    input_ = MountInput::none;
    prompt_.clear();
    output_.clear();
    deadline_ = std::chrono::steady_clock::now() + std::chrono::minutes(2);
    return true;
}

std::optional<std::string> UsbMount::poll()
{
    if (!pending()) return std::nullopt;
    int status{};
    pid_t done;
    do {
        done = ::waitpid(child_, &status, WNOHANG);
    } while (done < 0 && errno == EINTR);
    char buf[512];
    ssize_t n;
    while ((n = ::read(terminal_, buf, sizeof(buf))) > 0) {
        output_.append(buf, static_cast<std::size_t>(n));
        if (output_.size() > 8192) output_.erase(0, output_.size() - 8192);
    }
    if (done != 0) {
        child_         = -1;
        const int code = done > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        std::string result;
        if (code == 125)
            result = "Could not open the USB authorization terminal.";
        else if (code == 127)
            result = "Install udisks2 to mount this volume.";
        else if (code != 0)
            result = mount_error(display_text(output_));
        close_terminal();
        return result;
    }
    const auto next = terminal_input();
    if (next != MountInput::none) {
        if (next != input_) deadline_ = std::chrono::steady_clock::now() + std::chrono::minutes(2);
        prompt_ = display_text(output_);
    } else
        prompt_.clear();
    input_ = next;
    if (std::chrono::steady_clock::now() < deadline_) return std::nullopt;
    cancel();
    return "USB mount authorization timed out.";
}
}  // namespace disk_test
