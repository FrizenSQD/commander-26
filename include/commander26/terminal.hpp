#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace commander26 {

enum class KeyCode {
    None,
    Char,
    Enter,
    Escape,
    Tab,
    BackTab,
    Backspace,
    Delete,
    Insert,
    Space,
    Up,
    Down,
    Left,
    Right,
    Home,
    End,
    PageUp,
    PageDown,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    Resize,
};

struct KeyEvent {
    KeyCode code = KeyCode::None;
    char32_t ch = 0;
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
};

struct TermSize {
    int cols = 80;
    int rows = 24;

    constexpr bool operator==(const TermSize&) const noexcept = default;
};

class Terminal {
public:
    Terminal();
    ~Terminal();

    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    bool is_interactive_tty() const noexcept;
    bool enter_raw_mode();
    void leave_raw_mode() noexcept;
    bool in_raw_mode() const noexcept { return raw_active_; }

    TermSize query_size() const noexcept;
    std::optional<KeyEvent> poll_event(int timeout_ms = 50);
    bool write_frame(std::string_view data) noexcept;

private:
    bool raw_active_ = false;
    struct PlatformState;
    PlatformState* platform_ = nullptr;
};

// Pure helper for encoding a Unicode codepoint to UTF-8 (useful for keyboard input)
void append_codepoint_utf8(std::string& out, char32_t cp);

} // namespace commander26
