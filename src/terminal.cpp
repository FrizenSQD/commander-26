#include "commander26/terminal.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#ifndef DISABLE_NEWLINE_AUTO_RETURN
#define DISABLE_NEWLINE_AUTO_RETURN 0x0008
#endif
#else
#include <csignal>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace commander26 {

void append_codepoint_utf8(std::string& out, char32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

#ifdef _WIN32

struct Terminal::PlatformState {
    HANDLE in_handle = INVALID_HANDLE_VALUE;
    HANDLE out_handle = INVALID_HANDLE_VALUE;
    DWORD orig_in_mode = 0;
    DWORD orig_out_mode = 0;
    UINT orig_in_cp = 0;
    UINT orig_out_cp = 0;
    bool modes_saved = false;
};

Terminal::Terminal() : platform_(new PlatformState()) {
    platform_->in_handle = GetStdHandle(STD_INPUT_HANDLE);
    platform_->out_handle = GetStdHandle(STD_OUTPUT_HANDLE);
}

Terminal::~Terminal() {
    leave_raw_mode();
    delete platform_;
}

bool Terminal::is_interactive_tty() const noexcept {
    if (platform_->in_handle == INVALID_HANDLE_VALUE ||
        platform_->out_handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD in_mode = 0;
    DWORD out_mode = 0;
    return GetConsoleMode(platform_->in_handle, &in_mode) != 0 &&
           GetConsoleMode(platform_->out_handle, &out_mode) != 0;
}

bool Terminal::enter_raw_mode() {
    if (raw_active_) {
        return true;
    }
    if (!is_interactive_tty()) {
        return false;
    }
    if (!GetConsoleMode(platform_->in_handle, &platform_->orig_in_mode) ||
        !GetConsoleMode(platform_->out_handle, &platform_->orig_out_mode)) {
        return false;
    }
    platform_->orig_in_cp = GetConsoleCP();
    platform_->orig_out_cp = GetConsoleOutputCP();
    platform_->modes_saved = true;

    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);

    const DWORD new_out_mode =
        platform_->orig_out_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN;
    if (!SetConsoleMode(platform_->out_handle, new_out_mode)) {
        // Fallback without DISABLE_NEWLINE_AUTO_RETURN on older conhost
        SetConsoleMode(
            platform_->out_handle, platform_->orig_out_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }

    DWORD new_in_mode = platform_->orig_in_mode;
    new_in_mode &= ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT);
    new_in_mode |= ENABLE_WINDOW_INPUT | ENABLE_EXTENDED_FLAGS;
    new_in_mode &= ~ENABLE_QUICK_EDIT_MODE;
    if (!SetConsoleMode(platform_->in_handle, new_in_mode)) {
        leave_raw_mode();
        return false;
    }

    raw_active_ = true;
    // Enter alternate screen buffer, hide cursor, clear screen
    write_frame("\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H");
    return true;
}

void Terminal::leave_raw_mode() noexcept {
    if (raw_active_) {
        write_frame("\x1b[0m\x1b[?25h\x1b[?1049l");
        raw_active_ = false;
    }
    if (platform_->modes_saved) {
        SetConsoleMode(platform_->in_handle, platform_->orig_in_mode);
        SetConsoleMode(platform_->out_handle, platform_->orig_out_mode);
        SetConsoleCP(platform_->orig_in_cp);
        SetConsoleOutputCP(platform_->orig_out_cp);
        platform_->modes_saved = false;
    }
}

TermSize Terminal::query_size() const noexcept {
    TermSize sz{80, 24};
    CONSOLE_SCREEN_BUFFER_INFO csbi{};
    if (GetConsoleScreenBufferInfo(platform_->out_handle, &csbi)) {
        sz.cols = std::max(20, static_cast<int>(csbi.srWindow.Right - csbi.srWindow.Left + 1));
        sz.rows = std::max(10, static_cast<int>(csbi.srWindow.Bottom - csbi.srWindow.Top + 1));
    }
    return sz;
}

std::optional<KeyEvent> Terminal::poll_event(int timeout_ms) {
    if (!raw_active_) {
        return std::nullopt;
    }
    const DWORD wait_ms = timeout_ms < 0 ? INFINITE : static_cast<DWORD>(timeout_ms);
    if (WaitForSingleObject(platform_->in_handle, wait_ms) != WAIT_OBJECT_0) {
        return std::nullopt;
    }

    while (true) {
        DWORD available = 0;
        if (!GetNumberOfConsoleInputEvents(platform_->in_handle, &available) || available == 0) {
            return std::nullopt;
        }
        INPUT_RECORD rec{};
        DWORD read_count = 0;
        if (!ReadConsoleInputW(platform_->in_handle, &rec, 1, &read_count) || read_count == 0) {
            return std::nullopt;
        }

        if (rec.EventType == WINDOW_BUFFER_SIZE_EVENT) {
            return KeyEvent{KeyCode::Resize, 0, false, false, false};
        }
        if (rec.EventType != KEY_EVENT || !rec.Event.KeyEvent.bKeyDown) {
            continue;
        }

        const KEY_EVENT_RECORD& ke = rec.Event.KeyEvent;
        const DWORD mods = ke.dwControlKeyState;
        const bool ctrl = (mods & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
        const bool alt = (mods & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) != 0;
        const bool shift = (mods & SHIFT_PRESSED) != 0;

        KeyEvent ev{};
        ev.ctrl = ctrl;
        ev.alt = alt;
        ev.shift = shift;

        switch (ke.wVirtualKeyCode) {
            case VK_RETURN:
                ev.code = KeyCode::Enter;
                return ev;
            case VK_ESCAPE:
                ev.code = KeyCode::Escape;
                return ev;
            case VK_TAB:
                ev.code = shift ? KeyCode::BackTab : KeyCode::Tab;
                return ev;
            case VK_BACK:
                ev.code = KeyCode::Backspace;
                return ev;
            case VK_DELETE:
                ev.code = KeyCode::Delete;
                return ev;
            case VK_INSERT:
                ev.code = KeyCode::Insert;
                return ev;
            case VK_SPACE:
                if (!ctrl && !alt) {
                    ev.code = KeyCode::Space;
                    ev.ch = U' ';
                    return ev;
                }
                break;
            case VK_UP:
                ev.code = KeyCode::Up;
                return ev;
            case VK_DOWN:
                ev.code = KeyCode::Down;
                return ev;
            case VK_LEFT:
                ev.code = KeyCode::Left;
                return ev;
            case VK_RIGHT:
                ev.code = KeyCode::Right;
                return ev;
            case VK_HOME:
                ev.code = KeyCode::Home;
                return ev;
            case VK_END:
                ev.code = KeyCode::End;
                return ev;
            case VK_PRIOR:
                ev.code = KeyCode::PageUp;
                return ev;
            case VK_NEXT:
                ev.code = KeyCode::PageDown;
                return ev;
            case VK_F1:
                ev.code = KeyCode::F1;
                return ev;
            case VK_F2:
                ev.code = KeyCode::F2;
                return ev;
            case VK_F3:
                ev.code = KeyCode::F3;
                return ev;
            case VK_F4:
                ev.code = KeyCode::F4;
                return ev;
            case VK_F5:
                ev.code = KeyCode::F5;
                return ev;
            case VK_F6:
                ev.code = KeyCode::F6;
                return ev;
            case VK_F7:
                ev.code = KeyCode::F7;
                return ev;
            case VK_F8:
                ev.code = KeyCode::F8;
                return ev;
            case VK_F9:
                ev.code = KeyCode::F9;
                return ev;
            case VK_F10:
                ev.code = KeyCode::F10;
                return ev;
            default:
                break;
        }

        const wchar_t wc = ke.uChar.UnicodeChar;
        if (ctrl && ke.wVirtualKeyCode >= 'A' && ke.wVirtualKeyCode <= 'Z') {
            ev.code = KeyCode::Char;
            ev.ch = static_cast<char32_t>('a' + (ke.wVirtualKeyCode - 'A'));
            return ev;
        }
        if (wc >= 0x20) {
            ev.code = KeyCode::Char;
            ev.ch = static_cast<char32_t>(wc);
            return ev;
        }
    }
}

bool Terminal::write_frame(std::string_view data) noexcept {
    if (data.empty()) {
        return true;
    }
    std::size_t written_total = 0;
    while (written_total < data.size()) {
        DWORD chunk_written = 0;
        const DWORD to_write = static_cast<DWORD>(
            std::min<std::size_t>(data.size() - written_total, 65536));
        if (!WriteFile(
                platform_->out_handle,
                data.data() + written_total,
                to_write,
                &chunk_written,
                nullptr)) {
            return false;
        }
        written_total += chunk_written;
    }
    return true;
}

#else // POSIX implementation (Linux / macOS)

namespace {

volatile std::sig_atomic_t g_sigwinch_received = 0;

void handle_sigwinch(int) noexcept {
    g_sigwinch_received = 1;
}

bool read_byte_timeout(int fd, unsigned char& out, int timeout_ms) noexcept {
    struct pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLIN;
    const int rc = ::poll(&pfd, 1, timeout_ms);
    if (rc <= 0 || (pfd.revents & POLLIN) == 0) {
        return false;
    }
    const ssize_t n = ::read(fd, &out, 1);
    return n == 1;
}

KeyEvent decode_escape_sequence(int fd) noexcept {
    unsigned char b1 = 0;
    if (!read_byte_timeout(fd, b1, 25)) {
        return KeyEvent{KeyCode::Escape, 0, false, false, false};
    }

    if (b1 == 'O') {
        unsigned char b2 = 0;
        if (!read_byte_timeout(fd, b2, 25)) {
            return KeyEvent{KeyCode::Escape, 0, false, false, false};
        }
        switch (b2) {
            case 'P': return KeyEvent{KeyCode::F1, 0, false, false, false};
            case 'Q': return KeyEvent{KeyCode::F2, 0, false, false, false};
            case 'R': return KeyEvent{KeyCode::F3, 0, false, false, false};
            case 'S': return KeyEvent{KeyCode::F4, 0, false, false, false};
            case 'H': return KeyEvent{KeyCode::Home, 0, false, false, false};
            case 'F': return KeyEvent{KeyCode::End, 0, false, false, false};
            default:  return KeyEvent{KeyCode::None, 0, false, false, false};
        }
    }

    if (b1 == '[') {
        std::array<char, 16> seq{};
        std::size_t len = 0;
        while (len + 1 < seq.size()) {
            unsigned char ch = 0;
            if (!read_byte_timeout(fd, ch, 25)) {
                break;
            }
            seq[len++] = static_cast<char>(ch);
            if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '~') {
                break;
            }
        }
        const std::string_view sv(seq.data(), len);
        if (sv == "A") return KeyEvent{KeyCode::Up, 0, false, false, false};
        if (sv == "B") return KeyEvent{KeyCode::Down, 0, false, false, false};
        if (sv == "C") return KeyEvent{KeyCode::Right, 0, false, false, false};
        if (sv == "D") return KeyEvent{KeyCode::Left, 0, false, false, false};
        if (sv == "H" || sv == "1~") return KeyEvent{KeyCode::Home, 0, false, false, false};
        if (sv == "F" || sv == "4~") return KeyEvent{KeyCode::End, 0, false, false, false};
        if (sv == "Z") return KeyEvent{KeyCode::BackTab, 0, false, false, true};
        if (sv == "2~") return KeyEvent{KeyCode::Insert, 0, false, false, false};
        if (sv == "3~") return KeyEvent{KeyCode::Delete, 0, false, false, false};
        if (sv == "5~") return KeyEvent{KeyCode::PageUp, 0, false, false, false};
        if (sv == "6~") return KeyEvent{KeyCode::PageDown, 0, false, false, false};
        if (sv == "11~" || sv == "P") return KeyEvent{KeyCode::F1, 0, false, false, false};
        if (sv == "12~" || sv == "Q") return KeyEvent{KeyCode::F2, 0, false, false, false};
        if (sv == "13~" || sv == "R") return KeyEvent{KeyCode::F3, 0, false, false, false};
        if (sv == "14~" || sv == "S") return KeyEvent{KeyCode::F4, 0, false, false, false};
        if (sv == "15~") return KeyEvent{KeyCode::F5, 0, false, false, false};
        if (sv == "17~") return KeyEvent{KeyCode::F6, 0, false, false, false};
        if (sv == "18~") return KeyEvent{KeyCode::F7, 0, false, false, false};
        if (sv == "19~") return KeyEvent{KeyCode::F8, 0, false, false, false};
        if (sv == "20~") return KeyEvent{KeyCode::F9, 0, false, false, false};
        if (sv == "21~") return KeyEvent{KeyCode::F10, 0, false, false, false};
        return KeyEvent{KeyCode::None, 0, false, false, false};
    }

    if (b1 >= 0x20 && b1 < 0x7F) {
        return KeyEvent{KeyCode::Char, static_cast<char32_t>(b1), false, true, false};
    }
    return KeyEvent{KeyCode::Escape, 0, false, false, false};
}

} // namespace

struct Terminal::PlatformState {
    struct termios orig_termios{};
    bool termios_saved = false;
};

Terminal::Terminal() : platform_(new PlatformState()) {}

Terminal::~Terminal() {
    leave_raw_mode();
    delete platform_;
}

bool Terminal::is_interactive_tty() const noexcept {
    return ::isatty(STDIN_FILENO) != 0 && ::isatty(STDOUT_FILENO) != 0;
}

bool Terminal::enter_raw_mode() {
    if (raw_active_) {
        return true;
    }
    if (!is_interactive_tty()) {
        return false;
    }
    if (::tcgetattr(STDIN_FILENO, &platform_->orig_termios) != 0) {
        return false;
    }
    platform_->termios_saved = true;

    struct termios raw = platform_->orig_termios;
    raw.c_iflag &= ~static_cast<tcflag_t>(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= ~static_cast<tcflag_t>(OPOST);
    raw.c_cflag |= static_cast<tcflag_t>(CS8);
    raw.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;

    if (::tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) {
        platform_->termios_saved = false;
        return false;
    }

    struct sigaction sa{};
    sa.sa_handler = handle_sigwinch;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    ::sigaction(SIGWINCH, &sa, nullptr);

    raw_active_ = true;
    write_frame("\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H");
    return true;
}

void Terminal::leave_raw_mode() noexcept {
    if (raw_active_) {
        write_frame("\x1b[0m\x1b[?25h\x1b[?1049l");
        raw_active_ = false;
    }
    if (platform_->termios_saved) {
        ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &platform_->orig_termios);
        platform_->termios_saved = false;
    }
}

TermSize Terminal::query_size() const noexcept {
    TermSize sz{80, 24};
    struct winsize ws{};
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        sz.cols = std::max(20, static_cast<int>(ws.ws_col));
        sz.rows = std::max(10, static_cast<int>(ws.ws_row));
    }
    return sz;
}

std::optional<KeyEvent> Terminal::poll_event(int timeout_ms) {
    if (!raw_active_) {
        return std::nullopt;
    }
    if (g_sigwinch_received) {
        g_sigwinch_received = 0;
        return KeyEvent{KeyCode::Resize, 0, false, false, false};
    }

    unsigned char ch = 0;
    if (!read_byte_timeout(STDIN_FILENO, ch, timeout_ms)) {
        if (g_sigwinch_received) {
            g_sigwinch_received = 0;
            return KeyEvent{KeyCode::Resize, 0, false, false, false};
        }
        return std::nullopt;
    }

    if (ch == 0x1B) {
        return decode_escape_sequence(STDIN_FILENO);
    }
    if (ch == '\r' || ch == '\n') {
        return KeyEvent{KeyCode::Enter, 0, false, false, false};
    }
    if (ch == '\t') {
        return KeyEvent{KeyCode::Tab, 0, false, false, false};
    }
    if (ch == 0x7F || ch == 0x08) {
        return KeyEvent{KeyCode::Backspace, 0, false, false, false};
    }
    if (ch == ' ') {
        return KeyEvent{KeyCode::Space, U' ', false, false, false};
    }
    if (ch >= 1 && ch <= 26) {
        return KeyEvent{
            KeyCode::Char,
            static_cast<char32_t>('a' + (ch - 1)),
            true,
            false,
            false};
    }

    // Decode UTF-8 multi-byte codepoint
    if ((ch & 0x80u) == 0) {
        return KeyEvent{KeyCode::Char, static_cast<char32_t>(ch), false, false, false};
    }

    char32_t cp = 0;
    int extra = 0;
    if ((ch & 0xE0u) == 0xC0u) {
        cp = ch & 0x1Fu;
        extra = 1;
    } else if ((ch & 0xF0u) == 0xE0u) {
        cp = ch & 0x0Fu;
        extra = 2;
    } else if ((ch & 0xF8u) == 0xF0u) {
        cp = ch & 0x07u;
        extra = 3;
    }
    for (int i = 0; i < extra; ++i) {
        unsigned char cont = 0;
        if (!read_byte_timeout(STDIN_FILENO, cont, 10)) {
            return std::nullopt;
        }
        cp = (cp << 6) | (cont & 0x3Fu);
    }
    return KeyEvent{KeyCode::Char, cp, false, false, false};
}

bool Terminal::write_frame(std::string_view data) noexcept {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t n = ::write(STDOUT_FILENO, data.data() + sent, data.size() - sent);
        if (n <= 0) {
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

#endif

} // namespace commander26
