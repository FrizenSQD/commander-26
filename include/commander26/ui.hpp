#pragma once

#include "commander26/bookmarks.hpp"
#include "commander26/fuzzy.hpp"
#include "commander26/git_status.hpp"
#include "commander26/model.hpp"
#include "commander26/terminal.hpp"
#include "commander26/theme.hpp"
#include "commander26/viewer.hpp"

#include <cstddef>
#include <filesystem>
#include <ostream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace commander26 {

struct Cell {
    std::string glyph = " ";
    Style style{};

    bool operator==(const Cell& other) const noexcept = default;
};

class ScreenBuffer {
public:
    ScreenBuffer(int cols = 80, int rows = 24);

    void resize(int cols, int rows);
    void clear(const Style& style);

    int cols() const noexcept { return cols_; }
    int rows() const noexcept { return rows_; }

    const Cell& at(int x, int y) const;
    void put(int x, int y, std::string_view glyph, const Style& style);
    void write_text(
        int x,
        int y,
        std::string_view utf8_text,
        const Style& style,
        int max_cols = -1);

    void fill_rect(int x, int y, int w, int h, std::string_view glyph, const Style& style);
    void draw_box(
        int x,
        int y,
        int w,
        int h,
        const Style& border_style,
        const Style& fill_style,
        std::string_view title = "",
        const Style& title_style = {},
        bool double_border = false);

    // Produces TrueColor ANSI output. If `prev` has matching dimensions, emits minimal cell diffs.
    std::string render_ansi(const ScreenBuffer* prev = nullptr) const;

    // Plain UTF-8 text snapshot (rows separated by '\n') for testing & diagnostics.
    std::string to_plain_text() const;

private:
    int cols_ = 80;
    int rows_ = 24;
    std::vector<Cell> cells_;
};

struct PaneState {
    std::filesystem::path current_dir;
    ListOptions list_opts{};
    std::vector<FileEntry> all_entries;
    std::vector<std::size_t> visible_indices;
    std::vector<std::vector<std::size_t>> match_highlights;
    std::unordered_set<std::string> selected_names;
    std::string filter_query;
    bool filter_active = false;
    std::size_t cursor = 0;
    std::size_t scroll_offset = 0;
    GitRepoState git;
    DiskSpaceInfo disk;
    std::string last_error;

    void reload(bool query_git = true);
    void apply_filter();
    const FileEntry* current_entry() const noexcept;
    void move_cursor(int delta) noexcept;
    void ensure_visible(int list_height) noexcept;
    void toggle_select_current();
    std::vector<std::filesystem::path> selected_or_current_paths() const;
    std::size_t hidden_selected_count() const noexcept;
    std::uintmax_t selected_total_bytes() const noexcept;
};

enum class ModalKind {
    None,
    Help,
    Viewer,
    Info,
    ConfirmDelete,
    PromptMkdir,
    PromptCopy,
    PromptMove,
    QuickJump,
    Bookmarks,
};

struct ModalState {
    ModalKind kind = ModalKind::None;
    std::string title;
    std::string input_text;
    std::string message;
    std::vector<std::filesystem::path> target_paths;

    // Viewer state
    FileInspection inspection;
    bool hex_mode = false;
    std::size_t scroll_line = 0;

    // Info / DirSize state
    FileEntry info_entry;
    DirSizeStats dir_stats;
    bool has_dir_stats = false;

    // Quick-Jump / Bookmarks selection
    std::vector<FuzzyRankedItem> jump_results;
    std::size_t list_cursor = 0;
};

class CommanderApp {
public:
    CommanderApp(
        std::filesystem::path left_dir,
        std::filesystem::path right_dir,
        ThemeId initial_theme = ThemeId::ClassicNC,
        std::filesystem::path bookmarks_file = BookmarkStore::default_storage_path(),
        bool enable_git_probe = true);

    // Interactive TUI loop
    int run_interactive();

    // Renders the complete dual-pane UI + active modal into `buf`.
    void render(ScreenBuffer& buf) const;

    // Processes a single keyboard/resize event. Returns false if the user requested quit.
    bool handle_event(const KeyEvent& ev, TermSize term_size = {120, 40});

    ThemeId theme_id() const noexcept { return theme_id_; }
    void set_theme(ThemeId id) noexcept { theme_id_ = id; }
    int active_pane_index() const noexcept { return active_pane_; }
    const PaneState& left_pane() const noexcept { return panes_[0]; }
    const PaneState& right_pane() const noexcept { return panes_[1]; }
    const ModalState& modal() const noexcept { return modal_; }
    const std::string& status_message() const noexcept { return status_message_; }

private:
    PaneState& active_pane() noexcept { return panes_[active_pane_]; }
    PaneState& inactive_pane() noexcept { return panes_[1 - active_pane_]; }
    const PaneState& active_pane() const noexcept { return panes_[active_pane_]; }
    const PaneState& inactive_pane() const noexcept { return panes_[1 - active_pane_]; }

    void open_viewer(bool start_in_hex);
    void open_info_modal();
    void open_copy_prompt();
    void open_move_prompt();
    void open_mkdir_prompt();
    void open_delete_confirm();
    void open_quick_jump();
    void refresh_quick_jump();
    void open_bookmarks_modal();
    void execute_modal_confirm();
    bool handle_modal_event(const KeyEvent& ev, int viewport_rows);
    void navigate_active_to(const std::filesystem::path& dir, std::string_view focus_name = "");

    void render_header(ScreenBuffer& buf, const ThemePalette& theme) const;
    void render_pane(
        ScreenBuffer& buf,
        const ThemePalette& theme,
        const PaneState& pane,
        bool is_active,
        int x,
        int y,
        int w,
        int h) const;
    void render_status_bar(ScreenBuffer& buf, const ThemePalette& theme) const;
    void render_keybar(ScreenBuffer& buf, const ThemePalette& theme) const;
    void render_modal(ScreenBuffer& buf, const ThemePalette& theme) const;

    PaneState panes_[2];
    int active_pane_ = 0;
    ThemeId theme_id_ = ThemeId::ClassicNC;
    BookmarkStore bookmarks_;
    ModalState modal_;
    std::string status_message_;
    bool status_is_error_ = false;
    bool enable_git_probe_ = true;
    bool should_quit_ = false;
};

// Non-interactive CLI commands (usable from scripts & automated tests)
int run_cli_inspect(
    const std::filesystem::path& file,
    bool hex_mode,
    std::size_t max_lines,
    std::size_t start_offset,
    std::ostream& out,
    std::ostream& err);

int run_cli_fuzzy(
    const std::filesystem::path& dir,
    std::string_view query,
    std::size_t max_results,
    std::ostream& out,
    std::ostream& err);

int run_cli_tree(
    const std::filesystem::path& dir,
    std::size_t max_depth,
    bool show_hidden,
    std::ostream& out,
    std::ostream& err);

void print_cli_help(std::ostream& out);
void print_cli_version(std::ostream& out);

} // namespace commander26
