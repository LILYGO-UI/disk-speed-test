#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <sys/types.h>

namespace disk_test {
struct StorageTarget;
enum class MountInput { none, identity, secret };

// Only the local UDisks/polkit client receives input on this private terminal.
class UsbMount {
public:
    UsbMount()                            = default;
    UsbMount(const UsbMount &)            = delete;
    UsbMount &operator=(const UsbMount &) = delete;
    ~UsbMount();
    bool pending() const
    {
        return child_ > 0;
    }
    MountInput input() const
    {
        return input_;
    }
    const std::string &prompt() const
    {
        return prompt_;
    }
    std::string start(const StorageTarget &target);
    std::optional<std::string> poll();  // Empty string on success.
    bool respond(std::string_view answer);
    void cancel();

private:
    MountInput terminal_input() const;
    void close_terminal();
    pid_t child_      = -1;
    int terminal_     = -1;
    MountInput input_ = MountInput::none;
    std::string output_, prompt_;
    std::chrono::steady_clock::time_point deadline_;
};
}  // namespace disk_test
