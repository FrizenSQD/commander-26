#include "commander26/ui.hpp"
#include "commander26/version.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <iomanip>
#include <ranges>
#include <sstream>

namespace commander26 {

namespace fs = std::filesystem;

namespace {

std::string format_sgr(const Style& st) {
    std::string out;
    out.reserve(48);
    out.append("\x1b[0");
    if (st.bold) {
        out.append(";1");
    }
    if (st.dim) {
        out.append(";2");
    }
    if (st.underline) {
        out.append(";4");
    }
    out.append(std::format(
        ";38;2;{};{};{};48;2;{};{};{}m",
        st.fg.r,
        st.fg.g,
        st.fg.b,
        st.bg.r,
        st.bg.g,
        st.bg.b));
    return out;
}

std::string ellipsize_left(std::string_view text, std::size_t max_cols) {
    if (max_cols == 0) {
        return {};
    }
    const auto glyphs = utf8_split_glyphs(text);
    if (glyphs.size() <= max_cols) {
        return std::string(text);
    }
    if (max_cols <= 3) {
        return std::string(max_cols, '.');
    }
    std::string out = "...";
    const std::size_t keep = max_cols - 3;
    for (std::size_t i = glyphs.size() - keep; i < glyphs.size(); ++i) {
        out.append(glyphs[i]);
    }
    return out;
}

std::string ellipsize_right(std::string_view text, std::size_t max_cols) {
    if (max_cols == 0) {
        return {};
    }
    const auto glyphs = utf8_split_glyphs(text);
    if (glyphs.size() <= max_cols) {
        return std::string(text);
    }
    if (max_cols <= 3) {
        return std::string(max_cols, '.');
    }
    std::string out;
    const std::size_t keep = max_cols - 3;
    for (std::size_t i = 0; i < keep; ++i) {
        out.append(glyphs[i]);
    }
    out.append("...");
    return out;
}

void pop_last_utf8_char(std::string& s) {
    if (s.empty()) {
        return;
    }
    std::size_t i = s.size() - 1;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0u) == 0x80u) {
        --i;
    }
    s.erase(i);
}

Style syntax_style_for(const ThemePalette& theme, SyntaxKind kind) noexcept {
    switch (kind) {
        case SyntaxKind::Plain:
            return theme.syntax_plain;
        case SyntaxKind::Keyword:
            return theme.syntax_keyword;
        case SyntaxKind::Type:
            return theme.syntax_type;
        case SyntaxKind::String:
            return theme.syntax_string;
        case SyntaxKind::Comment:
            return theme.syntax_comment;
        case SyntaxKind::Number:
            return theme.syntax_number;
        case SyntaxKind::Preprocessor:
            return theme.syntax_preproc;
    }
    return theme.syntax_plain;
}

Style git_badge_style(const ThemePalette& theme, GitBadge badge, bool on_cursor, bool active) noexcept {
    Style base = on_cursor ? (active ? theme.cursor_active : theme.cursor_inactive) : theme.app_bg;
    if (on_cursor && active) {
        return base;
    }
    switch (badge) {
        case GitBadge::Modified:
            base.fg = theme.git_modified.fg;
            base.bold = true;
            break;
        case GitBadge::Added:
        case GitBadge::Renamed:
            base.fg = theme.git_added.fg;
            base.bold = true;
            break;
        case GitBadge::Untracked:
            base.fg = theme.git_untracked.fg;
            break;
        case GitBadge::Deleted:
        case GitBadge::Conflict:
            base.fg = theme.git_conflict.fg;
            base.bold = true;
            break;
        case GitBadge::None:
            break;
    }
    return base;
}

} // namespace

// ============================================================================
// ScreenBuffer
// ============================================================================

ScreenBuffer::ScreenBuffer(int cols, int rows) {
    resize(cols, rows);
}

void ScreenBuffer::resize(int cols, int rows) {
    cols_ = std::max(1, cols);
    rows_ = std::max(1, rows);
    cells_.assign(static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_), Cell{});
}

void ScreenBuffer::clear(const Style& style) {
    for (auto& cell : cells_) {
        cell.glyph = " ";
        cell.style = style;
    }
}

const Cell& ScreenBuffer::at(int x, int y) const {
    static const Cell kEmpty{};
    if (x < 0 || y < 0 || x >= cols_ || y >= rows_) {
        return kEmpty;
    }
    return cells_[static_cast<std::size_t>(y) * static_cast<std::size_t>(cols_) +
                  static_cast<std::size_t>(x)];
}

void ScreenBuffer::put(int x, int y, std::string_view glyph, const Style& style) {
    if (x < 0 || y < 0 || x >= cols_ || y >= rows_) {
        return;
    }
    auto& cell = cells_[static_cast<std::size_t>(y) * static_cast<std::size_t>(cols_) +
                        static_cast<std::size_t>(x)];
    cell.glyph = glyph.empty() ? " " : std::string(glyph);
    cell.style = style;
}

void ScreenBuffer::write_text(
    int x,
    int y,
    std::string_view utf8_text,
    const Style& style,
    int max_cols) {
    if (y < 0 || y >= rows_ || x >= cols_) {
        return;
    }
    const int limit = max_cols < 0 ? (cols_ - x) : std::min(max_cols, cols_ - x);
    if (limit <= 0) {
        return;
    }

    const auto glyphs = utf8_split_glyphs(utf8_text);
    int col = 0;
    for (const auto& g : glyphs) {
        if (col >= limit) {
            break;
        }
        const int tx = x + col;
        if (tx >= 0 && tx < cols_) {
            put(tx, y, g, style);
        }
        ++col;
    }
}

void ScreenBuffer::fill_rect(int x, int y, int w, int h, std::string_view glyph, const Style& style) {
    if (w <= 0 || h <= 0) {
        return;
    }
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(cols_, x + w);
    const int y1 = std::min(rows_, y + h);
    for (int ry = y0; ry < y1; ++ry) {
        for (int rx = x0; rx < x1; ++rx) {
            put(rx, ry, glyph, style);
        }
    }
}

void ScreenBuffer::draw_box(
    int x,
    int y,
    int w,
    int h,
    const Style& border_style,
    const Style& fill_style,
    std::string_view title,
    const Style& title_style,
    bool double_border) {
    if (w < 2 || h < 2) {
        return;
    }
    const std::string_view tl = double_border ? "╔" : "┌";
    const std::string_view tr = double_border ? "╗" : "┐";
    const std::string_view bl = double_border ? "╚" : "└";
    const std::string_view br = double_border ? "╝" : "┘";
    const std::string_view hz = double_border ? "═" : "─";
    const std::string_view vt = double_border ? "║" : "│";

    fill_rect(x + 1, y + 1, w - 2, h - 2, " ", fill_style);

    put(x, y, tl, border_style);
    put(x + w - 1, y, tr, border_style);
    put(x, y + h - 1, bl, border_style);
    put(x + w - 1, y + h - 1, br, border_style);

    for (int rx = x + 1; rx < x + w - 1; ++rx) {
        put(rx, y, hz, border_style);
        put(rx, y + h - 1, hz, border_style);
    }
    for (int ry = y + 1; ry < y + h - 1; ++ry) {
        put(x, ry, vt, border_style);
        put(x + w - 1, ry, vt, border_style);
    }

    if (!title.empty() && w > 6) {
        const std::string decorated = " " + ellipsize_left(title, static_cast<std::size_t>(w - 6)) + " ";
        const int title_w = static_cast<int>(utf8_codepoint_count(decorated));
        const int start_x = x + std::max(2, (w - title_w) / 2);
        write_text(start_x, y, decorated, title_style, w - 4);
    }
}

std::string ScreenBuffer::render_ansi(const ScreenBuffer* prev) const {
    const bool use_diff = prev != nullptr && prev->cols_ == cols_ && prev->rows_ == rows_;

    std::string out;
    out.reserve(static_cast<std::size_t>(cols_ * rows_) * 8);
    // Synchronized output begin (DEC mode 2026)
    out.append("\x1b[?2026h");

    bool has_style = false;
    Style current_style{};
    int cursor_x = -1;
    int cursor_y = -1;

    for (int y = 0; y < rows_; ++y) {
        for (int x = 0; x < cols_; ++x) {
            const Cell& cell = at(x, y);
            if (use_diff && prev->at(x, y) == cell) {
                continue;
            }
            if (cursor_y != y || cursor_x != x) {
                out.append(std::format("\x1b[{};{}H", y + 1, x + 1));
                cursor_x = x;
                cursor_y = y;
            }
            if (!has_style || cell.style != current_style) {
                out.append(format_sgr(cell.style));
                current_style = cell.style;
                has_style = true;
            }
            out.append(cell.glyph);
            ++cursor_x;
        }
    }

    out.append("\x1b[0m\x1b[?2026l");
    return out;
}

std::string ScreenBuffer::to_plain_text() const {
    std::string out;
    out.reserve(static_cast<std::size_t>(cols_ + 1) * static_cast<std::size_t>(rows_));
    for (int y = 0; y < rows_; ++y) {
        for (int x = 0; x < cols_; ++x) {
            out.append(at(x, y).glyph);
        }
        if (y + 1 < rows_) {
            out.push_back('\n');
        }
    }
    return out;
}

// ============================================================================
// PaneState
// ============================================================================

void PaneState::reload(bool query_git) {
    std::string prev_name;
    if (const auto* cur = current_entry()) {
        prev_name = cur->name;
    }

    last_error.clear();
    all_entries = list_directory(current_dir, list_opts, &last_error);
    disk = query_disk_space(current_dir);
    if (query_git) {
        git = inspect_git_repo(current_dir, true);
    } else {
        git = GitRepoState{};
    }

    // Prune stale selections no longer present in this directory
    std::unordered_set<std::string> present;
    present.reserve(all_entries.size());
    for (const auto& e : all_entries) {
        present.insert(e.name);
    }
    std::erase_if(selected_names, [&present](const std::string& name) {
        return !present.contains(name);
    });

    apply_filter();

    if (!prev_name.empty()) {
        for (std::size_t i = 0; i < visible_indices.size(); ++i) {
            if (all_entries[visible_indices[i]].name == prev_name) {
                cursor = i;
                break;
            }
        }
    }
}

void PaneState::apply_filter() {
    visible_indices.clear();
    match_highlights.clear();

    const auto ranked = filter_entries(all_entries, filter_query);
    visible_indices.reserve(ranked.size());
    match_highlights.reserve(ranked.size());

    for (const auto& item : ranked) {
        visible_indices.push_back(item.entry_index);
        match_highlights.push_back(item.match.positions);
    }

    if (visible_indices.empty()) {
        cursor = 0;
        scroll_offset = 0;
    } else if (cursor >= visible_indices.size()) {
        cursor = visible_indices.size() - 1;
    }
}

const FileEntry* PaneState::current_entry() const noexcept {
    if (visible_indices.empty() || cursor >= visible_indices.size()) {
        return nullptr;
    }
    const std::size_t idx = visible_indices[cursor];
    if (idx >= all_entries.size()) {
        return nullptr;
    }
    return &all_entries[idx];
}

void PaneState::move_cursor(int delta) noexcept {
    if (visible_indices.empty()) {
        cursor = 0;
        return;
    }
    const long long next =
        std::clamp<long long>(static_cast<long long>(cursor) + delta, 0,
                              static_cast<long long>(visible_indices.size()) - 1);
    cursor = static_cast<std::size_t>(next);
}

void PaneState::ensure_visible(int list_height) noexcept {
    if (list_height <= 0 || visible_indices.empty()) {
        scroll_offset = 0;
        return;
    }
    const std::size_t h = static_cast<std::size_t>(list_height);
    if (cursor < scroll_offset) {
        scroll_offset = cursor;
    } else if (cursor >= scroll_offset + h) {
        scroll_offset = cursor - h + 1;
    }
}

void PaneState::toggle_select_current() {
    const FileEntry* entry = current_entry();
    if (!entry || entry->is_parent) {
        move_cursor(1);
        return;
    }
    if (selected_names.contains(entry->name)) {
        selected_names.erase(entry->name);
    } else {
        selected_names.insert(entry->name);
    }
    move_cursor(1);
}

std::vector<fs::path> PaneState::selected_or_current_paths() const {
    std::vector<fs::path> paths;
    if (!selected_names.empty()) {
        for (const std::size_t idx : visible_indices) {
            if (idx < all_entries.size()) {
                const auto& entry = all_entries[idx];
                if (!entry.is_parent && selected_names.contains(entry.name)) {
                    paths.push_back(entry.full_path);
                }
            }
        }
        return paths;
    }
    if (const auto* cur = current_entry(); cur != nullptr && !cur->is_parent) {
        paths.push_back(cur->full_path);
    }
    return paths;
}

std::size_t PaneState::hidden_selected_count() const noexcept {
    if (selected_names.empty()) {
        return 0;
    }
    std::size_t visible_sel = 0;
    for (const std::size_t idx : visible_indices) {
        if (idx < all_entries.size()) {
            const auto& entry = all_entries[idx];
            if (!entry.is_parent && selected_names.contains(entry.name)) {
                ++visible_sel;
            }
        }
    }
    return selected_names.size() > visible_sel ? (selected_names.size() - visible_sel) : 0;
}

std::uintmax_t PaneState::selected_total_bytes() const noexcept {
    std::uintmax_t sum = 0;
    for (const auto& entry : all_entries) {
        if (!entry.is_directory && selected_names.contains(entry.name)) {
            sum += entry.size;
        }
    }
    return sum;
}

// ============================================================================
// CommanderApp
// ============================================================================

CommanderApp::CommanderApp(
    fs::path left_dir,
    fs::path right_dir,
    ThemeId initial_theme,
    fs::path bookmarks_file,
    bool enable_git_probe)
    : theme_id_(initial_theme),
      bookmarks_(std::move(bookmarks_file)),
      enable_git_probe_(enable_git_probe) {
    std::error_code ec;
    const fs::path fallback = fs::current_path(ec);
    panes_[0].current_dir = fs::exists(left_dir, ec) ? fs::weakly_canonical(left_dir, ec) : fallback;
    panes_[1].current_dir = fs::exists(right_dir, ec) ? fs::weakly_canonical(right_dir, ec) : fallback;

    bookmarks_.load();
    panes_[0].reload(enable_git_probe_);
    panes_[1].reload(enable_git_probe_);
    status_message_ =
        "Ready | Tab: switch pane | /: fuzzy filter | Ctrl+P: quick-jump | Ctrl+B: bookmarks | F1: help";
}

int CommanderApp::run_interactive() {
    Terminal term;
    if (!term.is_interactive_tty()) {
        return 1;
    }
    if (!term.enter_raw_mode()) {
        return 1;
    }

    TermSize sz = term.query_size();
    ScreenBuffer curr_buf(sz.cols, sz.rows);
    ScreenBuffer prev_buf(sz.cols, sz.rows);
    bool first_frame = true;

    while (!should_quit_) {
        const TermSize polled_sz = term.query_size();
        if (polled_sz != sz) {
            sz = polled_sz;
            curr_buf.resize(sz.cols, sz.rows);
            prev_buf.resize(sz.cols, sz.rows);
            first_frame = true;
        }

        const int list_height = std::max(1, sz.rows - 6);
        panes_[0].ensure_visible(list_height);
        panes_[1].ensure_visible(list_height);

        render(curr_buf);
        const std::string ansi = curr_buf.render_ansi(first_frame ? nullptr : &prev_buf);
        term.write_frame(ansi);
        prev_buf = curr_buf;
        first_frame = false;

        auto ev = term.poll_event(60);
        if (!ev) {
            continue;
        }
        if (ev->code == KeyCode::Resize) {
            first_frame = true;
            continue;
        }
        if (!handle_event(*ev, sz)) {
            break;
        }
    }

    term.leave_raw_mode();
    return 0;
}

void CommanderApp::navigate_active_to(const fs::path& dir, std::string_view focus_name) {
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        status_message_ = "Cannot open directory: " + path_to_utf8(dir);
        status_is_error_ = true;
        return;
    }
    auto& pane = active_pane();
    pane.current_dir = fs::weakly_canonical(dir, ec);
    if (ec) {
        pane.current_dir = dir;
    }
    pane.filter_query.clear();
    pane.filter_active = false;
    pane.selected_names.clear();
    pane.cursor = 0;
    pane.scroll_offset = 0;
    pane.reload(enable_git_probe_);

    if (!focus_name.empty()) {
        for (std::size_t i = 0; i < pane.visible_indices.size(); ++i) {
            if (pane.all_entries[pane.visible_indices[i]].name == focus_name) {
                pane.cursor = i;
                break;
            }
        }
    }
    status_message_ = "Opened " + path_to_utf8(pane.current_dir);
    status_is_error_ = false;
}

void CommanderApp::open_viewer(bool start_in_hex) {
    const FileEntry* entry = active_pane().current_entry();
    if (!entry || entry->is_parent) {
        status_message_ = "Select a file to inspect";
        status_is_error_ = false;
        return;
    }
    if (entry->is_directory) {
        open_info_modal();
        return;
    }

    modal_ = ModalState{};
    modal_.kind = ModalKind::Viewer;
    modal_.inspection = load_file_for_inspection(entry->full_path);
    if (!modal_.inspection.ok()) {
        status_message_ = modal_.inspection.error;
        status_is_error_ = true;
        modal_.kind = ModalKind::None;
        return;
    }
    modal_.hex_mode = start_in_hex || modal_.inspection.is_binary;
    modal_.scroll_line = 0;
    modal_.title = entry->name;
}

void CommanderApp::open_info_modal() {
    const FileEntry* entry = active_pane().current_entry();
    if (!entry || entry->is_parent) {
        status_message_ = "No item under cursor";
        status_is_error_ = false;
        return;
    }

    modal_ = ModalState{};
    modal_.kind = ModalKind::Info;
    modal_.title = "Item Inspector: " + entry->name;
    modal_.info_entry = *entry;
    if (entry->is_directory) {
        modal_.dir_stats = compute_directory_size(entry->full_path);
        modal_.has_dir_stats = true;
    }
}

void CommanderApp::open_copy_prompt() {
    const auto targets = active_pane().selected_or_current_paths();
    const std::size_t hidden_sel = active_pane().hidden_selected_count();
    if (targets.empty()) {
        if (hidden_sel > 0) {
            status_message_ = std::format("0 visible selected to copy ({} hidden by filter)", hidden_sel);
        } else {
            status_message_ = "Nothing selected to copy";
        }
        status_is_error_ = true;
        return;
    }
    if (hidden_sel > 0) {
        status_message_ = std::format("Note: {} selected item{} hidden by filter (excluded)", hidden_sel, hidden_sel == 1 ? "" : "s");
        status_is_error_ = false;
    }
    modal_ = ModalState{};
    modal_.kind = ModalKind::PromptCopy;
    modal_.target_paths = targets;
    modal_.title = std::format("Copy {} item{} to directory", targets.size(), targets.size() == 1 ? "" : "s");
    modal_.input_text = path_to_utf8(inactive_pane().current_dir);
}

void CommanderApp::open_move_prompt() {
    const auto targets = active_pane().selected_or_current_paths();
    const std::size_t hidden_sel = active_pane().hidden_selected_count();
    if (targets.empty()) {
        if (hidden_sel > 0) {
            status_message_ = std::format("0 visible selected to move ({} hidden by filter)", hidden_sel);
        } else {
            status_message_ = "Nothing selected to move/rename";
        }
        status_is_error_ = true;
        return;
    }
    if (hidden_sel > 0) {
        status_message_ = std::format("Note: {} selected item{} hidden by filter (excluded)", hidden_sel, hidden_sel == 1 ? "" : "s");
        status_is_error_ = false;
    }
    modal_ = ModalState{};
    modal_.kind = ModalKind::PromptMove;
    modal_.target_paths = targets;
    if (targets.size() == 1) {
        modal_.title = "Move / Rename '" + path_to_utf8(targets[0].filename()) + "'";
        modal_.input_text = path_to_utf8(inactive_pane().current_dir / targets[0].filename());
    } else {
        modal_.title = std::format("Move {} items to directory", targets.size());
        modal_.input_text = path_to_utf8(inactive_pane().current_dir);
    }
}

void CommanderApp::open_mkdir_prompt() {
    modal_ = ModalState{};
    modal_.kind = ModalKind::PromptMkdir;
    modal_.title = "Create Directory (F7)";
    modal_.input_text.clear();
}

void CommanderApp::open_delete_confirm() {
    const auto targets = active_pane().selected_or_current_paths();
    const std::size_t hidden_sel = active_pane().hidden_selected_count();
    if (targets.empty()) {
        if (hidden_sel > 0) {
            status_message_ = std::format("0 visible selected to delete ({} hidden by filter)", hidden_sel);
        } else {
            status_message_ = "Nothing selected to delete";
        }
        status_is_error_ = true;
        return;
    }
    if (hidden_sel > 0) {
        status_message_ = std::format("Note: {} selected item{} hidden by filter (excluded)", hidden_sel, hidden_sel == 1 ? "" : "s");
        status_is_error_ = false;
    }
    modal_ = ModalState{};
    modal_.kind = ModalKind::ConfirmDelete;
    modal_.target_paths = targets;
    modal_.title = "Confirm Permanent Delete (F8)";
    if (targets.size() == 1) {
        modal_.message = "Delete '" + path_to_utf8(targets[0].filename()) + "'? Press Y/Enter to confirm, N/Esc to cancel.";
    } else {
        std::string names;
        const std::size_t preview_count = std::min<std::size_t>(targets.size(), 5);
        for (std::size_t i = 0; i < preview_count; ++i) {
            if (i > 0) names += ", ";
            names += path_to_utf8(targets[i].filename());
        }
        if (targets.size() > preview_count) {
            names += std::format(", +{} more", targets.size() - preview_count);
        }
        modal_.message = std::format(
            "Delete {} selected items [{}]? Press Y/Enter to confirm, N/Esc to cancel.",
            targets.size(), names);
    }
}

void CommanderApp::open_quick_jump() {
    modal_ = ModalState{};
    modal_.kind = ModalKind::QuickJump;
    modal_.title = "Quick-Jump Fuzzy Search (Ctrl+P)";
    modal_.input_text.clear();
    refresh_quick_jump();
}

void CommanderApp::refresh_quick_jump() {
    modal_.jump_results = quick_jump_search(
        active_pane().current_dir,
        modal_.input_text,
        5,
        3000,
        40,
        active_pane().list_opts.show_hidden);
    modal_.list_cursor = 0;
}

void CommanderApp::open_bookmarks_modal() {
    bookmarks_.load();
    modal_ = ModalState{};
    modal_.kind = ModalKind::Bookmarks;
    modal_.title = "Directory Bookmarks (Ctrl+B)";
    modal_.list_cursor = 0;
}

void CommanderApp::execute_modal_confirm() {
    const ModalKind kind = modal_.kind;
    switch (kind) {
        case ModalKind::PromptMkdir: {
            const auto res = safe_mkdir(active_pane().current_dir, modal_.input_text);
            status_message_ = res.message;
            status_is_error_ = !res.ok;
            modal_ = ModalState{};
            panes_[0].reload(enable_git_probe_);
            panes_[1].reload(enable_git_probe_);
            break;
        }
        case ModalKind::PromptCopy: {
            const fs::path dest = utf8_to_path(modal_.input_text);
            std::size_t ok_count = 0;
            std::string last_err;
            for (const auto& src : modal_.target_paths) {
                const auto res = safe_copy(src, dest, false);
                if (res.ok) {
                    ++ok_count;
                } else {
                    last_err = res.message;
                }
            }
            if (last_err.empty()) {
                status_message_ = std::format("Copied {} item{}", ok_count, ok_count == 1 ? "" : "s");
                status_is_error_ = false;
            } else {
                status_message_ = std::format("Copied {}/{}: {}", ok_count, modal_.target_paths.size(), last_err);
                status_is_error_ = true;
            }
            active_pane().selected_names.clear();
            modal_ = ModalState{};
            panes_[0].reload(enable_git_probe_);
            panes_[1].reload(enable_git_probe_);
            break;
        }
        case ModalKind::PromptMove: {
            const fs::path dest = utf8_to_path(modal_.input_text);
            std::size_t ok_count = 0;
            std::string last_err;
            for (const auto& src : modal_.target_paths) {
                const auto res = safe_move_or_rename(src, dest, false);
                if (res.ok) {
                    ++ok_count;
                } else {
                    last_err = res.message;
                }
            }
            if (last_err.empty()) {
                status_message_ = std::format("Moved {} item{}", ok_count, ok_count == 1 ? "" : "s");
                status_is_error_ = false;
            } else {
                status_message_ = std::format("Moved {}/{}: {}", ok_count, modal_.target_paths.size(), last_err);
                status_is_error_ = true;
            }
            active_pane().selected_names.clear();
            modal_ = ModalState{};
            panes_[0].reload(enable_git_probe_);
            panes_[1].reload(enable_git_probe_);
            break;
        }
        case ModalKind::ConfirmDelete: {
            std::size_t ok_count = 0;
            std::string last_err;
            for (const auto& target : modal_.target_paths) {
                const auto res = safe_delete(target);
                if (res.ok) {
                    ++ok_count;
                } else {
                    last_err = res.message;
                }
            }
            if (last_err.empty()) {
                status_message_ = std::format("Deleted {} item{}", ok_count, ok_count == 1 ? "" : "s");
                status_is_error_ = false;
            } else {
                status_message_ = std::format("Deleted {}/{}: {}", ok_count, modal_.target_paths.size(), last_err);
                status_is_error_ = true;
            }
            active_pane().selected_names.clear();
            modal_ = ModalState{};
            panes_[0].reload(enable_git_probe_);
            panes_[1].reload(enable_git_probe_);
            break;
        }
        case ModalKind::QuickJump: {
            if (modal_.list_cursor < modal_.jump_results.size()) {
                const auto picked = modal_.jump_results[modal_.list_cursor];
                modal_ = ModalState{};
                if (picked.is_directory) {
                    navigate_active_to(picked.path);
                } else {
                    navigate_active_to(
                        picked.path.parent_path(), path_to_utf8(picked.path.filename()));
                }
            } else {
                modal_ = ModalState{};
            }
            break;
        }
        case ModalKind::Bookmarks: {
            const auto& items = bookmarks_.items();
            if (modal_.list_cursor < items.size()) {
                const fs::path target = items[modal_.list_cursor].path;
                modal_ = ModalState{};
                navigate_active_to(target);
            } else {
                modal_ = ModalState{};
            }
            break;
        }
        default:
            modal_ = ModalState{};
            break;
    }
}

bool CommanderApp::handle_modal_event(const KeyEvent& ev, int viewport_rows) {
    if (ev.code == KeyCode::Escape || ev.code == KeyCode::F10) {
        modal_ = ModalState{};
        return true;
    }

    switch (modal_.kind) {
        case ModalKind::Help:
        case ModalKind::Info:
            if (ev.code == KeyCode::Enter || ev.code == KeyCode::Space ||
                (ev.code == KeyCode::Char && (ev.ch == U'q' || ev.ch == U'Q'))) {
                modal_ = ModalState{};
            }
            return true;

        case ModalKind::Viewer: {
            const std::size_t total_rows =
                modal_.hex_mode ? hex_row_count(modal_.inspection.raw_bytes.size())
                                : modal_.inspection.lines.size();
            const std::size_t page = static_cast<std::size_t>(std::max(1, viewport_rows - 8));
            const std::size_t max_scroll = total_rows > page ? (total_rows - page) : 0;

            if (ev.code == KeyCode::Char && (ev.ch == U'h' || ev.ch == U'H')) {
                modal_.hex_mode = !modal_.hex_mode;
                modal_.scroll_line = 0;
            } else if (ev.code == KeyCode::Tab) {
                modal_.hex_mode = !modal_.hex_mode;
                modal_.scroll_line = 0;
            } else if (ev.code == KeyCode::Char && (ev.ch == U'q' || ev.ch == U'Q')) {
                modal_ = ModalState{};
            } else if (ev.code == KeyCode::Down) {
                modal_.scroll_line = std::min(max_scroll, modal_.scroll_line + 1);
            } else if (ev.code == KeyCode::Up) {
                modal_.scroll_line = modal_.scroll_line > 0 ? modal_.scroll_line - 1 : 0;
            } else if (ev.code == KeyCode::PageDown || ev.code == KeyCode::Space) {
                modal_.scroll_line = std::min(max_scroll, modal_.scroll_line + page);
            } else if (ev.code == KeyCode::PageUp) {
                modal_.scroll_line = modal_.scroll_line > page ? modal_.scroll_line - page : 0;
            } else if (ev.code == KeyCode::Home) {
                modal_.scroll_line = 0;
            } else if (ev.code == KeyCode::End) {
                modal_.scroll_line = max_scroll;
            }
            return true;
        }

        case ModalKind::ConfirmDelete:
            if (ev.code == KeyCode::Enter ||
                (ev.code == KeyCode::Char && (ev.ch == U'y' || ev.ch == U'Y'))) {
                execute_modal_confirm();
            } else if (ev.code == KeyCode::Char && (ev.ch == U'n' || ev.ch == U'N')) {
                modal_ = ModalState{};
                status_message_ = "Delete cancelled";
                status_is_error_ = false;
            }
            return true;

        case ModalKind::PromptMkdir:
        case ModalKind::PromptCopy:
        case ModalKind::PromptMove:
            if (ev.code == KeyCode::Enter) {
                execute_modal_confirm();
            } else if (ev.code == KeyCode::Backspace) {
                pop_last_utf8_char(modal_.input_text);
            } else if (ev.code == KeyCode::Space) {
                modal_.input_text.push_back(' ');
            } else if (ev.code == KeyCode::Char && !ev.ctrl && !ev.alt && ev.ch >= 0x20) {
                append_codepoint_utf8(modal_.input_text, ev.ch);
            }
            return true;

        case ModalKind::QuickJump:
            if (ev.code == KeyCode::Enter) {
                execute_modal_confirm();
            } else if (ev.code == KeyCode::Down) {
                if (modal_.list_cursor + 1 < modal_.jump_results.size()) {
                    ++modal_.list_cursor;
                }
            } else if (ev.code == KeyCode::Up) {
                if (modal_.list_cursor > 0) {
                    --modal_.list_cursor;
                }
            } else if (ev.code == KeyCode::Backspace) {
                pop_last_utf8_char(modal_.input_text);
                refresh_quick_jump();
            } else if (ev.code == KeyCode::Space) {
                modal_.input_text.push_back(' ');
                refresh_quick_jump();
            } else if (ev.code == KeyCode::Char && !ev.ctrl && !ev.alt && ev.ch >= 0x20) {
                append_codepoint_utf8(modal_.input_text, ev.ch);
                refresh_quick_jump();
            }
            return true;

        case ModalKind::Bookmarks: {
            const auto& items = bookmarks_.items();
            if (ev.code == KeyCode::Enter) {
                execute_modal_confirm();
            } else if (ev.code == KeyCode::Down) {
                if (modal_.list_cursor + 1 < items.size()) {
                    ++modal_.list_cursor;
                }
            } else if (ev.code == KeyCode::Up) {
                if (modal_.list_cursor > 0) {
                    --modal_.list_cursor;
                }
            } else if (ev.code == KeyCode::Char && (ev.ch == U'a' || ev.ch == U'A')) {
                std::string label = path_to_utf8(active_pane().current_dir.filename());
                if (label.empty()) {
                    label = path_to_utf8(active_pane().current_dir);
                }
                bookmarks_.add_or_update(label, active_pane().current_dir);
                bookmarks_.save();
                status_message_ = "Bookmarked '" + label + "'";
                status_is_error_ = false;
            } else if (ev.code == KeyCode::Char && (ev.ch == U'd' || ev.ch == U'D')) {
                if (modal_.list_cursor < items.size()) {
                    const std::string name = items[modal_.list_cursor].name;
                    bookmarks_.remove(name);
                    bookmarks_.save();
                    if (modal_.list_cursor >= bookmarks_.items().size() && modal_.list_cursor > 0) {
                        --modal_.list_cursor;
                    }
                    status_message_ = "Removed bookmark '" + name + "'";
                    status_is_error_ = false;
                }
            }
            return true;
        }

        case ModalKind::None:
            return true;
    }
    return true;
}

bool CommanderApp::handle_event(const KeyEvent& ev, TermSize term_size) {
    if (modal_.kind != ModalKind::None) {
        return handle_modal_event(ev, term_size.rows);
    }

    auto& pane = active_pane();
    const int list_height = std::max(1, term_size.rows - 6);

    // Live '/' fuzzy filter input mode
    if (pane.filter_active) {
        if (ev.code == KeyCode::Escape) {
            pane.filter_active = false;
            pane.filter_query.clear();
            pane.apply_filter();
            status_message_ = "Filter cleared";
            status_is_error_ = false;
            return true;
        }
        if (ev.code == KeyCode::Enter) {
            pane.filter_active = false;
            return true;
        }
        if (ev.code == KeyCode::Backspace) {
            if (pane.filter_query.empty()) {
                pane.filter_active = false;
            } else {
                pop_last_utf8_char(pane.filter_query);
                pane.apply_filter();
            }
            return true;
        }
        if (ev.code == KeyCode::Up) {
            pane.move_cursor(-1);
            pane.ensure_visible(list_height);
            return true;
        }
        if (ev.code == KeyCode::Down) {
            pane.move_cursor(1);
            pane.ensure_visible(list_height);
            return true;
        }
        if (ev.code == KeyCode::Space) {
            pane.filter_query.push_back(' ');
            pane.apply_filter();
            return true;
        }
        if (ev.code == KeyCode::Char && !ev.ctrl && !ev.alt && ev.ch >= 0x20) {
            append_codepoint_utf8(pane.filter_query, ev.ch);
            pane.apply_filter();
            return true;
        }
    }

    // Ctrl shortcuts
    if (ev.ctrl && ev.code == KeyCode::Char) {
        const char32_t lc = ev.ch;
        if (lc == U'q' || lc == U'c') {
            should_quit_ = true;
            return false;
        }
        if (lc == U'p') {
            open_quick_jump();
            return true;
        }
        if (lc == U'b' || lc == U'd') {
            open_bookmarks_modal();
            return true;
        }
        if (lc == U'r') {
            panes_[0].reload(enable_git_probe_);
            panes_[1].reload(enable_git_probe_);
            status_message_ = "Refreshed both panes";
            status_is_error_ = false;
            return true;
        }
        if (lc == U'h') {
            pane.list_opts.show_hidden = !pane.list_opts.show_hidden;
            pane.reload(enable_git_probe_);
            status_message_ =
                pane.list_opts.show_hidden ? "Showing hidden files" : "Hiding dot/hidden files";
            status_is_error_ = false;
            return true;
        }
    }

    switch (ev.code) {
        case KeyCode::Tab:
        case KeyCode::BackTab:
            active_pane_ = 1 - active_pane_;
            return true;

        case KeyCode::Up:
            pane.move_cursor(-1);
            pane.ensure_visible(list_height);
            return true;

        case KeyCode::Down:
            pane.move_cursor(1);
            pane.ensure_visible(list_height);
            return true;

        case KeyCode::PageUp:
            pane.move_cursor(-list_height);
            pane.ensure_visible(list_height);
            return true;

        case KeyCode::PageDown:
            pane.move_cursor(list_height);
            pane.ensure_visible(list_height);
            return true;

        case KeyCode::Home:
            pane.cursor = 0;
            pane.ensure_visible(list_height);
            return true;

        case KeyCode::End:
            if (!pane.visible_indices.empty()) {
                pane.cursor = pane.visible_indices.size() - 1;
            }
            pane.ensure_visible(list_height);
            return true;

        case KeyCode::Space:
        case KeyCode::Insert:
            pane.toggle_select_current();
            pane.ensure_visible(list_height);
            return true;

        case KeyCode::Enter:
        case KeyCode::Right: {
            const FileEntry* cur = pane.current_entry();
            if (!cur) {
                return true;
            }
            if (cur->is_parent) {
                const std::string prev_dir_name = path_to_utf8(pane.current_dir.filename());
                navigate_active_to(cur->full_path, prev_dir_name);
            } else if (cur->is_directory) {
                navigate_active_to(cur->full_path);
            } else if (ev.code == KeyCode::Enter) {
                open_viewer(false);
            }
            return true;
        }

        case KeyCode::Backspace:
        case KeyCode::Left: {
            const fs::path parent = pane.current_dir.parent_path();
            if (!parent.empty() && parent != pane.current_dir) {
                const std::string prev_dir_name = path_to_utf8(pane.current_dir.filename());
                navigate_active_to(parent, prev_dir_name);
            }
            return true;
        }

        case KeyCode::Escape:
            if (!pane.filter_query.empty()) {
                pane.filter_query.clear();
                pane.apply_filter();
                status_message_ = "Filter cleared";
                status_is_error_ = false;
            } else if (!pane.selected_names.empty()) {
                pane.selected_names.clear();
                status_message_ = "Selection cleared";
                status_is_error_ = false;
            }
            return true;

        case KeyCode::F1:
            modal_ = ModalState{};
            modal_.kind = ModalKind::Help;
            modal_.title = "Commander-26 Keyboard Reference (F1)";
            return true;

        case KeyCode::F2:
            open_info_modal();
            return true;

        case KeyCode::F3:
            open_viewer(false);
            return true;

        case KeyCode::F4:
            open_viewer(true);
            return true;

        case KeyCode::F5:
            open_copy_prompt();
            return true;

        case KeyCode::F6:
            open_move_prompt();
            return true;

        case KeyCode::F7:
            open_mkdir_prompt();
            return true;

        case KeyCode::F8:
        case KeyCode::Delete:
            open_delete_confirm();
            return true;

        case KeyCode::F9: {
            theme_id_ = next_theme(theme_id_);
            const auto& th = get_theme(theme_id_);
            status_message_ = std::format("Theme switched to {} ({})", th.display_name, th.id_name);
            status_is_error_ = false;
            return true;
        }

        case KeyCode::F10:
            should_quit_ = true;
            return false;

        case KeyCode::Char:
            if (ev.ch == U'/') {
                pane.filter_active = true;
                return true;
            }
            if (ev.ch == U'q' || ev.ch == U'Q') {
                should_quit_ = true;
                return false;
            }
            if (ev.ch == U'.') {
                pane.list_opts.show_hidden = !pane.list_opts.show_hidden;
                pane.reload(enable_git_probe_);
                status_message_ =
                    pane.list_opts.show_hidden ? "Showing hidden files" : "Hiding hidden files";
                status_is_error_ = false;
                return true;
            }
            if (ev.ch == U's') {
                pane.list_opts.sort_field = next_sort_field(pane.list_opts.sort_field);
                pane.reload(enable_git_probe_);
                status_message_ =
                    std::format("Sorted by {}", sort_field_label(pane.list_opts.sort_field));
                status_is_error_ = false;
                return true;
            }
            if (ev.ch == U'S') {
                pane.list_opts.sort_order = pane.list_opts.sort_order == SortOrder::Ascending
                                                ? SortOrder::Descending
                                                : SortOrder::Ascending;
                pane.reload(enable_git_probe_);
                status_message_ = pane.list_opts.sort_order == SortOrder::Ascending
                                      ? "Sort order: Ascending"
                                      : "Sort order: Descending";
                status_is_error_ = false;
                return true;
            }
            if (ev.ch == U't' || ev.ch == U'T') {
                theme_id_ = next_theme(theme_id_);
                const auto& th = get_theme(theme_id_);
                status_message_ = std::format("Theme switched to {}", th.display_name);
                status_is_error_ = false;
                return true;
            }
            return true;

        default:
            return true;
    }
}

void CommanderApp::render(ScreenBuffer& buf) const {
    const auto& theme = get_theme(theme_id_);
    buf.clear(theme.app_bg);

    const int cols = buf.cols();
    const int rows = buf.rows();

    render_header(buf, theme);

    const int pane_y = 1;
    const int pane_h = std::max(4, rows - 3);
    const int left_w = cols / 2;
    const int right_w = cols - left_w;

    render_pane(buf, theme, panes_[0], active_pane_ == 0, 0, pane_y, left_w, pane_h);
    render_pane(buf, theme, panes_[1], active_pane_ == 1, left_w, pane_y, right_w, pane_h);

    render_status_bar(buf, theme);
    render_keybar(buf, theme);

    if (modal_.kind != ModalKind::None) {
        render_modal(buf, theme);
    }
}

void CommanderApp::render_header(ScreenBuffer& buf, const ThemePalette& theme) const {
    const int cols = buf.cols();
    buf.fill_rect(0, 0, cols, 1, " ", theme.header_bar);

    const std::string brand = std::format(" COMMANDER-26 v{} ", kAppVersion);
    buf.write_text(0, 0, brand, theme.header_accent, cols);

    int x = static_cast<int>(utf8_codepoint_count(brand)) + 1;
    const std::string theme_tag = std::format("[Theme: {}]", theme.display_name);
    buf.write_text(x, 0, theme_tag, theme.header_bar, cols - x);
    x += static_cast<int>(utf8_codepoint_count(theme_tag)) + 2;

    const auto& ap = active_pane();
    if (ap.git.in_repo && x < cols - 12) {
        std::string git_pill = std::format(" git:{} ", ap.git.branch);
        if (ap.git.dirty) {
            git_pill.append(std::format("*{} ?{} ", ap.git.modified_count, ap.git.untracked_count));
        } else {
            git_pill.append("clean ");
        }
        buf.write_text(x, 0, git_pill, theme.git_branch, cols - x);
    }

    if (ap.disk.valid) {
        const std::string disk_str = std::format(" Free: {} ", format_size(ap.disk.available));
        const int dw = static_cast<int>(utf8_codepoint_count(disk_str));
        if (dw < cols - 20) {
            buf.write_text(cols - dw, 0, disk_str, theme.header_accent, dw);
        }
    }
}

void CommanderApp::render_pane(
    ScreenBuffer& buf,
    const ThemePalette& theme,
    const PaneState& pane,
    bool is_active,
    int x,
    int y,
    int w,
    int h) const {
    if (w < 8 || h < 4) {
        return;
    }

    const Style& border_st = is_active ? theme.border_active : theme.border_inactive;
    const Style& title_st = is_active ? theme.pane_title_active : theme.pane_title_inactive;

    const std::string sort_arrow = pane.list_opts.sort_order == SortOrder::Ascending ? "↑" : "↓";
    const std::string title = std::format(
        "{} [{}{}{}]",
        path_to_utf8(pane.current_dir),
        sort_field_label(pane.list_opts.sort_field),
        sort_arrow,
        pane.list_opts.show_hidden ? " H" : "");

    buf.draw_box(x, y, w, h, border_st, theme.app_bg, title, title_st, is_active);

    const int inner_x = x + 1;
    const int inner_w = w - 2;
    const bool show_date = inner_w >= 48;
    const int date_w = show_date ? 16 : 0;
    const int size_w = 10;
    const int prefix_w = 3; // selection marker + git badge + space
    const int name_w = std::max(8, inner_w - prefix_w - size_w - date_w - (show_date ? 2 : 1));

    // Column headers
    buf.fill_rect(inner_x, y + 1, inner_w, 1, " ", theme.app_bg);
    buf.write_text(inner_x + prefix_w, y + 1, "Name", theme.column_header, name_w);
    buf.write_text(inner_x + prefix_w + name_w + 1, y + 1, "      Size", theme.column_header, size_w);
    if (show_date) {
        buf.write_text(
            inner_x + prefix_w + name_w + 1 + size_w + 1,
            y + 1,
            "Modified",
            theme.column_header,
            date_w);
    }

    const int list_y = y + 2;
    const int list_h = std::max(0, h - 3);

    if (!pane.last_error.empty()) {
        buf.write_text(inner_x + 1, list_y, pane.last_error, theme.danger_accent, inner_w - 2);
    } else if (pane.visible_indices.empty()) {
        const std::string empty_msg =
            pane.filter_query.empty() ? "(empty directory)" : "(no fuzzy matches)";
        buf.write_text(inner_x + 1, list_y, empty_msg, theme.entry_hidden, inner_w - 2);
    } else {
        for (int row = 0; row < list_h; ++row) {
            const std::size_t vis_idx = pane.scroll_offset + static_cast<std::size_t>(row);
            if (vis_idx >= pane.visible_indices.size()) {
                break;
            }
            const FileEntry& entry = pane.all_entries[pane.visible_indices[vis_idx]];
            const bool on_cursor = vis_idx == pane.cursor;
            const bool selected = !entry.is_parent && pane.selected_names.contains(entry.name);
            const GitBadge gbadge =
                entry.is_parent ? GitBadge::None : lookup_git_badge(pane.git, entry.full_path);

            Style row_st = theme.entry_file;
            if (on_cursor) {
                row_st = is_active ? theme.cursor_active : theme.cursor_inactive;
            } else if (selected) {
                row_st = theme.entry_selected;
            } else if (entry.is_directory) {
                row_st = theme.entry_dir;
            } else if (entry.is_symlink) {
                row_st = theme.entry_symlink;
            } else if (entry.is_executable) {
                row_st = theme.entry_exec;
            } else if (entry.is_hidden) {
                row_st = theme.entry_hidden;
            }

            const int ry = list_y + row;
            buf.fill_rect(inner_x, ry, inner_w, 1, " ", row_st);

            // Selection checkbox & Git status badge
            buf.put(inner_x, ry, selected ? "*" : " ", row_st);
            const char badge_ch = static_cast<char>(gbadge);
            if (badge_ch != ' ') {
                buf.put(
                    inner_x + 1,
                    ry,
                    std::string_view(&badge_ch, 1),
                    git_badge_style(theme, gbadge, on_cursor, is_active));
            } else {
                buf.put(inner_x + 1, ry, " ", row_st);
            }

            // Build displayed name with directory/symlink suffix
            std::string display_name = entry.name;
            if (entry.is_directory && !entry.is_parent) {
                display_name.push_back('/');
            } else if (entry.is_symlink) {
                display_name.push_back('@');
            }
            const std::string truncated = ellipsize_right(display_name, static_cast<std::size_t>(name_w));
            buf.write_text(inner_x + prefix_w, ry, truncated, row_st, name_w);

            // Highlight fuzzy matched characters
            if (!pane.filter_query.empty() && vis_idx < pane.match_highlights.size()) {
                const auto& positions = pane.match_highlights[vis_idx];
                const auto glyphs = utf8_split_glyphs(truncated);
                const Style hl_st =
                    (on_cursor && is_active) ? theme.fuzzy_match_cursor : theme.fuzzy_match_hl;
                for (std::size_t pos : positions) {
                    if (pos < glyphs.size() && static_cast<int>(pos) < name_w) {
                        buf.put(inner_x + prefix_w + static_cast<int>(pos), ry, glyphs[pos], hl_st);
                    }
                }
            }

            // Right-aligned size
            const std::string size_text = entry.is_parent ? "<UP-DIR>"
                                                          : (entry.is_directory ? "<DIR>"
                                                                                : format_size(entry.size));
            const int sw = static_cast<int>(utf8_codepoint_count(size_text));
            const int size_col_x = inner_x + prefix_w + name_w + 1;
            const int pad_x = size_col_x + std::max(0, size_w - sw);
            buf.write_text(pad_x, ry, size_text, row_st, size_w);

            if (show_date) {
                const std::string date_text =
                    entry.is_parent ? "" : format_timestamp(entry.modified);
                buf.write_text(size_col_x + size_w + 1, ry, date_text, row_st, date_w);
            }
        }
    }

    // Bottom pane footer summary embedded on the lower border
    std::string footer;
    if (!pane.filter_query.empty()) {
        footer = std::format(
            " /{} ({}/{}) ", pane.filter_query, pane.visible_indices.size(), pane.all_entries.size());
    } else if (!pane.selected_names.empty()) {
        footer = std::format(
            " {} selected ({}) ",
            pane.selected_names.size(),
            format_size(pane.selected_total_bytes()));
    } else {
        footer = std::format(" {} items ", pane.visible_indices.size());
    }
    const int max_footer = std::max(0, w - 4);
    if (max_footer > 4) {
        buf.write_text(
            x + 2,
            y + h - 1,
            ellipsize_right(footer, static_cast<std::size_t>(max_footer)),
            is_active ? theme.column_header : theme.border_inactive,
            max_footer);
    }
}

void CommanderApp::render_status_bar(ScreenBuffer& buf, const ThemePalette& theme) const {
    const int cols = buf.cols();
    const int y = buf.rows() - 2;
    if (y < 0) {
        return;
    }

    const auto& ap = active_pane();
    if (ap.filter_active) {
        buf.fill_rect(0, y, cols, 1, " ", theme.filter_prompt);
        const std::string prompt = std::format(
            " FUZZY FILTER /: {}_   ({} matches | Enter: apply | Esc: clear) ",
            ap.filter_query,
            ap.visible_indices.size());
        buf.write_text(0, y, prompt, theme.filter_prompt, cols);
        return;
    }

    const Style bar_st = status_is_error_ ? theme.danger_accent : theme.status_bar;
    buf.fill_rect(0, y, cols, 1, " ", bar_st);

    std::string left = " " + status_message_;
    if (const auto* cur = ap.current_entry(); cur != nullptr && !status_is_error_) {
        const std::string perms = format_permissions(cur->permissions, cur->is_directory, cur->is_symlink);
        const std::string right = std::format(" {} | {} ", perms, cur->name);
        const int rw = static_cast<int>(utf8_codepoint_count(right));
        if (rw + 10 < cols) {
            buf.write_text(0, y, ellipsize_right(left, static_cast<std::size_t>(cols - rw - 1)), bar_st, cols - rw - 1);
            buf.write_text(cols - rw, y, right, theme.status_accent, rw);
            return;
        }
    }
    buf.write_text(0, y, ellipsize_right(left, static_cast<std::size_t>(cols)), bar_st, cols);
}

void CommanderApp::render_keybar(ScreenBuffer& buf, const ThemePalette& theme) const {
    const int cols = buf.cols();
    const int y = buf.rows() - 1;
    if (y < 0) {
        return;
    }

    constexpr std::array<std::pair<std::string_view, std::string_view>, 10> kKeys = {{
        {"F1", "Help"},
        {"F2", "Info"},
        {"F3", "View"},
        {"F4", "Hex"},
        {"F5", "Copy"},
        {"F6", "Move"},
        {"F7", "Mkdir"},
        {"F8", "Del"},
        {"F9", "Theme"},
        {"F10", "Quit"},
    }};

    buf.fill_rect(0, y, cols, 1, " ", theme.keybar_label);
    const int slot_w = std::max(7, cols / 10);
    int x = 0;
    for (std::size_t i = 0; i < kKeys.size() && x < cols; ++i) {
        const int this_w = (i + 1 == kKeys.size()) ? (cols - x) : std::min(slot_w, cols - x);
        const auto [num, label] = kKeys[i];
        const int nw = static_cast<int>(num.size());
        buf.write_text(x, y, num, theme.keybar_num, std::min(nw, this_w));
        if (this_w > nw) {
            buf.fill_rect(x + nw, y, this_w - nw, 1, " ", theme.keybar_label);
            buf.write_text(x + nw, y, label, theme.keybar_label, this_w - nw);
        }
        x += this_w;
    }
}

void CommanderApp::render_modal(ScreenBuffer& buf, const ThemePalette& theme) const {
    const int cols = buf.cols();
    const int rows = buf.rows();

    int mw = std::min(cols - 4, 96);
    int mh = std::min(rows - 4, 28);

    if (modal_.kind == ModalKind::PromptMkdir || modal_.kind == ModalKind::PromptCopy ||
        modal_.kind == ModalKind::PromptMove || modal_.kind == ModalKind::ConfirmDelete) {
        mw = std::min(cols - 4, 72);
        mh = std::min(rows - 4, 8);
    } else if (modal_.kind == ModalKind::Info) {
        mw = std::min(cols - 4, 76);
        mh = std::min(rows - 4, 15);
    } else if (modal_.kind == ModalKind::Viewer) {
        mw = std::max(30, cols - 4);
        mh = std::max(10, rows - 3);
    }

    if (mw < 20 || mh < 6) {
        return;
    }

    const int mx = (cols - mw) / 2;
    const int my = (rows - mh) / 2;

    const Style& border_st =
        modal_.kind == ModalKind::ConfirmDelete ? theme.danger_accent : theme.modal_border;
    buf.draw_box(mx, my, mw, mh, border_st, theme.modal_bg, modal_.title, theme.modal_title, true);

    const int ix = mx + 2;
    const int iw = mw - 4;

    switch (modal_.kind) {
        case ModalKind::Help: {
            constexpr std::array<std::string_view, 14> kLines = {
                "Navigation:  Arrows / PgUp / PgDn / Home / End   |  Tab: Switch Left/Right pane",
                "Enter/Right: Open directory or preview file      |  Backspace/Left: Parent dir",
                "Space/Ins:   Toggle selection checkbox           |  Esc: Clear filter/selection",
                "/:           Instant live fuzzy filter in pane   |  Ctrl+P: Global Quick-Jump",
                "Ctrl+B:      Directory bookmarks (~/.commander26-bookmarks)",
                ". / Ctrl+H:  Toggle hidden files                 |  s / S: Sort field / order",
                "Ctrl+R:      Refresh both panes                  |  t / F9: Switch theme",
                "-------------------------------------------------------------------------------",
                "F1  Help     |  F2  File/Dir Info & recursive size analyzer",
                "F3  Viewer   |  F4  Hex-Dump inspector (H or Tab switches Text <-> Hex)",
                "F5  Copy     |  F6  Move / Rename to opposite pane",
                "F7  Mkdir    |  F8  Delete with safety guardrails & confirmation",
                "F9  Theme    |  F10 Quit (or q / Ctrl+Q)",
                "Press Enter, Space, or Esc to close this help dialog.",
            };
            for (std::size_t i = 0; i < kLines.size() && static_cast<int>(i) < mh - 3; ++i) {
                buf.write_text(ix, my + 2 + static_cast<int>(i), kLines[i], theme.modal_bg, iw);
            }
            break;
        }

        case ModalKind::Info: {
            const auto& e = modal_.info_entry;
            std::vector<std::string> rows_text = {
                "Name:        " + e.name,
                "Path:        " + path_to_utf8(e.full_path),
                "Type:        " + std::string(e.is_symlink ? "Symlink" : (e.is_directory ? "Directory" : "Regular File")),
                "Permissions: " + format_permissions(e.permissions, e.is_directory, e.is_symlink),
                "Modified:    " + format_timestamp(e.modified),
            };
            if (modal_.has_dir_stats) {
                rows_text.push_back(
                    std::format("Total Size:  {} ({} bytes)", format_size(modal_.dir_stats.total_bytes), modal_.dir_stats.total_bytes));
                rows_text.push_back(
                    std::format("Contents:    {} files, {} subdirectories{}",
                                modal_.dir_stats.file_count,
                                modal_.dir_stats.dir_count,
                                modal_.dir_stats.truncated ? " (limit reached)" : ""));
            } else {
                rows_text.push_back(
                    std::format("Size:        {} ({} bytes)", format_size(e.size), e.size));
                rows_text.push_back("Language:    " + detect_language(e.full_path));
            }
            rows_text.push_back("");
            rows_text.push_back("Press Enter or Esc to close.");
            for (std::size_t i = 0; i < rows_text.size() && static_cast<int>(i) < mh - 3; ++i) {
                buf.write_text(ix, my + 2 + static_cast<int>(i), rows_text[i], theme.modal_bg, iw);
            }
            break;
        }

        case ModalKind::Viewer: {
            const auto& doc = modal_.inspection;
            const std::string sub = std::format(
                "Mode: {} | Lang: {} | Size: {}{} | H/Tab: toggle Text/Hex | Arrows/PgDn: scroll | Esc: close",
                modal_.hex_mode ? "HEX-DUMP" : "TEXT/CODE",
                doc.language_hint,
                format_size(doc.file_size),
                doc.truncated ? " (preview truncated)" : "");
            buf.write_text(ix, my + 1, ellipsize_right(sub, static_cast<std::size_t>(iw)), theme.column_header, iw);

            const int content_y = my + 2;
            const int content_h = std::max(1, mh - 3);

            if (modal_.hex_mode) {
                const auto hex_rows = slice_hex_rows(
                    doc.raw_bytes, modal_.scroll_line, static_cast<std::size_t>(content_h));
                for (std::size_t i = 0; i < hex_rows.size(); ++i) {
                    const std::string& f = hex_rows[i].formatted;
                    const int ry = content_y + static_cast<int>(i);
                    // Color offset (0..10), hex bytes (11..59), ascii (60..)
                    const std::size_t sep1 = f.find('|');
                    const std::size_t sep2 = f.rfind('|');
                    if (sep1 != std::string::npos && sep2 != std::string::npos && sep2 > sep1) {
                        buf.write_text(ix, ry, f.substr(0, sep1 + 1), theme.hex_offset, iw);
                        const int x2 = ix + static_cast<int>(sep1 + 1);
                        const std::size_t mid_len = sep2 - sep1;
                        buf.write_text(x2, ry, f.substr(sep1 + 1, mid_len), theme.hex_bytes, std::max(0, ix + iw - x2));
                        const int x3 = x2 + static_cast<int>(mid_len);
                        buf.write_text(x3, ry, f.substr(sep2 + 1), theme.hex_ascii, std::max(0, ix + iw - x3));
                    } else {
                        buf.write_text(ix, ry, f, theme.hex_bytes, iw);
                    }
                }
            } else {
                const auto lines = slice_text_lines(
                    doc, modal_.scroll_line, static_cast<std::size_t>(content_h));
                for (std::size_t i = 0; i < lines.size(); ++i) {
                    const int ry = content_y + static_cast<int>(i);
                    const std::string lno = std::format("{:5} │ ", lines[i].line_number);
                    buf.write_text(ix, ry, lno, theme.syntax_lineno, iw);
                    int cx = ix + 8;
                    for (const auto& seg : lines[i].segments) {
                        if (cx >= ix + iw) {
                            break;
                        }
                        const int rem = (ix + iw) - cx;
                        buf.write_text(cx, ry, seg.text, syntax_style_for(theme, seg.kind), rem);
                        cx += static_cast<int>(utf8_codepoint_count(seg.text));
                    }
                }
            }
            break;
        }

        case ModalKind::ConfirmDelete:
            buf.write_text(ix, my + 2, ellipsize_right(modal_.message, static_cast<std::size_t>(iw)), theme.modal_bg, iw);
            buf.write_text(ix, my + 4, "[Y / Enter] Confirm Delete      [N / Esc] Cancel", theme.danger_accent, iw);
            break;

        case ModalKind::PromptMkdir:
        case ModalKind::PromptCopy:
        case ModalKind::PromptMove:
            buf.write_text(ix, my + 2, "Target path / name:", theme.column_header, iw);
            buf.fill_rect(ix, my + 3, iw, 1, " ", theme.filter_prompt);
            buf.write_text(
                ix + 1,
                my + 3,
                ellipsize_left(modal_.input_text + "_", static_cast<std::size_t>(std::max(1, iw - 2))),
                theme.filter_prompt,
                iw - 2);
            buf.write_text(ix, my + 5, "[Enter] Confirm      [Esc] Cancel", theme.modal_bg, iw);
            break;

        case ModalKind::QuickJump: {
            buf.fill_rect(ix, my + 2, iw, 1, " ", theme.filter_prompt);
            buf.write_text(
                ix + 1,
                my + 2,
                "Query: " + modal_.input_text + "_",
                theme.filter_prompt,
                iw - 2);
            const int list_y = my + 4;
            const int list_h = std::max(1, mh - 6);
            if (modal_.jump_results.empty()) {
                buf.write_text(ix, list_y, "(no matching files or subdirectories)", theme.entry_hidden, iw);
            } else {
                const std::size_t start =
                    modal_.list_cursor >= static_cast<std::size_t>(list_h)
                        ? modal_.list_cursor - static_cast<std::size_t>(list_h) + 1
                        : 0;
                for (int r = 0; r < list_h && start + static_cast<std::size_t>(r) < modal_.jump_results.size(); ++r) {
                    const std::size_t idx = start + static_cast<std::size_t>(r);
                    const auto& item = modal_.jump_results[idx];
                    const bool sel = idx == modal_.list_cursor;
                    const Style st = sel ? theme.cursor_active : theme.modal_bg;
                    buf.fill_rect(ix, list_y + r, iw, 1, " ", st);
                    const std::string line =
                        std::format("{:4d}  {}", item.match.score, item.label);
                    buf.write_text(ix, list_y + r, ellipsize_right(line, static_cast<std::size_t>(iw)), st, iw);
                }
            }
            buf.write_text(ix, my + mh - 2, "[Enter] Jump   [Up/Down] Select   [Esc] Close", theme.column_header, iw);
            break;
        }

        case ModalKind::Bookmarks: {
            const auto& items = bookmarks_.items();
            const int list_y = my + 2;
            const int list_h = std::max(1, mh - 5);
            if (items.empty()) {
                buf.write_text(ix, list_y, "(no bookmarks yet — press 'a' to bookmark current directory)", theme.entry_hidden, iw);
            } else {
                for (int r = 0; r < list_h && static_cast<std::size_t>(r) < items.size(); ++r) {
                    const std::size_t idx = static_cast<std::size_t>(r);
                    const bool sel = idx == modal_.list_cursor;
                    const Style st = sel ? theme.cursor_active : theme.modal_bg;
                    buf.fill_rect(ix, list_y + r, iw, 1, " ", st);
                    const std::string line = std::format(
                        "{:<18}  {}", items[idx].name, path_to_utf8(items[idx].path));
                    buf.write_text(ix, list_y + r, ellipsize_right(line, static_cast<std::size_t>(iw)), st, iw);
                }
            }
            buf.write_text(ix, my + mh - 2, "[Enter] Jump   [a] Add current dir   [d] Delete   [Esc] Close", theme.column_header, iw);
            break;
        }

        case ModalKind::None:
            break;
    }
}

// ============================================================================
// Non-interactive CLI commands
// ============================================================================

void print_cli_version(std::ostream& out) {
    out << kAppName << " v" << kAppVersion << " (" << kAppLicense << ")\n"
        << kAppTagline << "\n"
        << "Author: " << kAppAuthor << "\n";
}

void print_cli_help(std::ostream& out) {
    out << kAppName << " v" << kAppVersion << " — " << kAppTagline << "\n\n"
        << "USAGE:\n"
        << "  commander-26 [left_dir] [right_dir] [--theme <name>]\n"
        << "  commander-26 --inspect <file> [--hex] [--lines <N>] [--offset <N>]\n"
        << "  commander-26 --fuzzy <dir> <query> [--limit <N>]\n"
        << "  commander-26 --tree <dir> [--depth <N>] [--hidden]\n"
        << "  commander-26 --version | --help\n\n"
        << "THEMES:\n"
        << "  classic-nc   Modernized 1986 Norton Commander cobalt blue & cyan/gold (default)\n"
        << "  obsidian-26  Charcoal dark surface with electric teal & warm amber\n"
        << "  amber-crt    Retro phosphor amber CRT terminal\n\n"
        << "INTERACTIVE KEYS:\n"
        << "  Tab          Switch active pane       /          Instant live fuzzy filter\n"
        << "  Space / Ins  Select files             Ctrl+P     Global Quick-Jump search\n"
        << "  Ctrl+B       Directory bookmarks      . / Ctrl+H Toggle hidden files\n"
        << "  s / S        Cycle sort field/order   F1..F10    Classic Commander bar\n";
}

int run_cli_inspect(
    const fs::path& file,
    bool hex_mode,
    std::size_t max_lines,
    std::size_t start_offset,
    std::ostream& out,
    std::ostream& err) {
    const FileInspection doc = load_file_for_inspection(file, 4 * 1024 * 1024);
    if (!doc.ok()) {
        err << "error: " << doc.error << "\n";
        return 1;
    }

    const bool use_hex = hex_mode || doc.is_binary;
    out << std::format(
        "File: {} | Size: {} ({} bytes) | Mode: {} | Language: {}\n",
        path_to_utf8(doc.path),
        format_size(doc.file_size),
        doc.file_size,
        use_hex ? "HEX-DUMP" : "TEXT",
        doc.language_hint);
    out << std::string(78, '-') << "\n";

    if (use_hex) {
        const auto rows = slice_hex_rows(doc.raw_bytes, start_offset, max_lines);
        for (const auto& r : rows) {
            out << r.formatted << "\n";
        }
        const std::size_t total = hex_row_count(doc.raw_bytes.size());
        if (start_offset + rows.size() < total) {
            out << std::format("... ({} more hex rows)\n", total - (start_offset + rows.size()));
        }
    } else {
        const auto lines = slice_text_lines(doc, start_offset, max_lines);
        for (const auto& row : lines) {
            out << std::format("{:5} | {}\n", row.line_number, row.raw_text);
        }
        if (start_offset + lines.size() < doc.lines.size()) {
            out << std::format(
                "... ({} more lines)\n", doc.lines.size() - (start_offset + lines.size()));
        }
    }
    return 0;
}

int run_cli_fuzzy(
    const fs::path& dir,
    std::string_view query,
    std::size_t max_results,
    std::ostream& out,
    std::ostream& err) {
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        err << "error: directory does not exist: " << path_to_utf8(dir) << "\n";
        return 1;
    }

    const auto results = quick_jump_search(dir, query, 6, 8000, max_results, false);
    out << std::format(
        "Fuzzy search in '{}' for '{}' ({} match{}):\n",
        path_to_utf8(dir),
        query,
        results.size(),
        results.size() == 1 ? "" : "es");
    for (const auto& item : results) {
        out << std::format("{:5d}  {}\n", item.match.score, item.label);
    }
    return 0;
}

int run_cli_tree(
    const fs::path& dir,
    std::size_t max_depth,
    bool show_hidden,
    std::ostream& out,
    std::ostream& err) {
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        err << "error: directory does not exist: " << path_to_utf8(dir) << "\n";
        return 1;
    }
    out << render_tree(dir, max_depth, 400, show_hidden);
    return 0;
}

} // namespace commander26
