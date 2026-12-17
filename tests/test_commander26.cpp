#include "commander26/bookmarks.hpp"
#include "commander26/fuzzy.hpp"
#include "commander26/git_status.hpp"
#include "commander26/model.hpp"
#include "commander26/theme.hpp"
#include "commander26/ui.hpp"
#include "commander26/viewer.hpp"

#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace commander26;

struct TestFailure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            throw TestFailure(std::string("CHECK failed at line ") + std::to_string(__LINE__) +   \
                              ": " #cond);                                                         \
        }                                                                                          \
    } while (0)

#define CHECK_EQ(a, b)                                                                             \
    do {                                                                                           \
        const auto& _va = (a);                                                                     \
        const auto& _vb = (b);                                                                     \
        if (!(_va == _vb)) {                                                                       \
            std::ostringstream _oss;                                                               \
            _oss << "CHECK_EQ failed at line " << __LINE__ << ": " #a " != " #b;                   \
            throw TestFailure(_oss.str());                                                         \
        }                                                                                          \
    } while (0)

class TempSandbox {
public:
    TempSandbox() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        root_ = fs::temp_directory_path() / ("commander26_test_" + std::to_string(stamp));
        fs::create_directories(root_);
    }

    ~TempSandbox() {
        std::error_code ec;
        fs::remove_all(root_, ec);
    }

    const fs::path& root() const noexcept { return root_; }

    fs::path write_text(const fs::path& rel, std::string_view content) const {
        const fs::path p = root_ / rel;
        fs::create_directories(p.parent_path());
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        return p;
    }

    fs::path write_bytes(const fs::path& rel, const std::vector<std::uint8_t>& bytes) const {
        const fs::path p = root_ / rel;
        fs::create_directories(p.parent_path());
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(
            reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
        return p;
    }

private:
    fs::path root_;
};

void test_fuzzy_basics_and_case_insensitivity() {
    const auto empty_q = fuzzy_match("", "anything.cpp");
    CHECK(empty_q.matched);
    CHECK(empty_q.positions.empty());

    const auto exact = fuzzy_match("viewer", "viewer");
    CHECK(exact.matched);
    CHECK_EQ(exact.positions.size(), std::size_t{6});

    const auto ci = fuzzy_match("ViEw", "viewer.cpp");
    CHECK(ci.matched);
    CHECK_EQ(ci.positions.size(), std::size_t{4});
    CHECK_EQ(ci.positions[0], std::size_t{0});
    CHECK_EQ(ci.positions[3], std::size_t{3});

    const auto miss = fuzzy_match("xyz", "viewer.cpp");
    CHECK(!miss.matched);
    CHECK(miss.positions.empty());

    const auto too_long = fuzzy_match("verylongquery", "short");
    CHECK(!too_long.matched);
}

void test_fuzzy_scoring_and_ranking_order() {
    const auto prefix = fuzzy_match("view", "viewer.cpp");
    const auto scattered = fuzzy_match("view", "very_important_extra_work.cpp");
    const auto middle = fuzzy_match("view", "preview_widget.cpp");

    CHECK(prefix.matched && scattered.matched && middle.matched);
    CHECK(prefix.score > middle.score);
    CHECK(middle.score > scattered.score);
}

void test_fuzzy_word_boundary_and_camelcase_positions() {
    const auto snake = fuzzy_match("fv", "file_viewer.cpp");
    CHECK(snake.matched);
    CHECK_EQ(snake.positions.size(), std::size_t{2});
    CHECK_EQ(snake.positions[0], std::size_t{0}); // 'f'
    CHECK_EQ(snake.positions[1], std::size_t{5}); // 'v' after '_'

    const auto camel = fuzzy_match("cc", "CommanderCore.hpp");
    CHECK(camel.matched);
    CHECK_EQ(camel.positions.size(), std::size_t{2});
    CHECK_EQ(camel.positions[0], std::size_t{0}); // 'C'
    CHECK_EQ(camel.positions[1], std::size_t{9}); // 'C' in Core
}

void test_fuzzy_filter_entries_and_quick_jump() {
    TempSandbox sb;
    sb.write_text("alpha.txt", "a");
    sb.write_text("src/viewer.cpp", "// viewer");
    sb.write_text("src/fuzzy.cpp", "// fuzzy");
    sb.write_text("include/commander26/viewer.hpp", "#pragma once");

    ListOptions opts;
    opts.include_parent_entry = false;
    const auto entries = list_directory(sb.root() / "src", opts);
    const auto filtered = filter_entries(entries, "vw");
    CHECK_EQ(filtered.size(), std::size_t{1});
    CHECK_EQ(filtered[0].label, std::string("viewer.cpp"));
    CHECK_EQ(filtered[0].match.positions.size(), std::size_t{2});

    const auto jump = quick_jump_search(sb.root(), "viewer");
    CHECK(jump.size() >= 2);
    CHECK(jump[0].label.find("viewer") != std::string::npos);
}

void test_formatters_size_and_permissions() {
    CHECK_EQ(format_size(0), std::string("0 B"));
    CHECK_EQ(format_size(512), std::string("512 B"));
    CHECK_EQ(format_size(1024), std::string("1.0 KiB"));
    CHECK_EQ(format_size(1536), std::string("1.5 KiB"));
    CHECK_EQ(format_size(5ull * 1024ull * 1024ull), std::string("5.0 MiB"));

    const auto rwxr_xr_x =
        fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
        fs::perms::others_read | fs::perms::others_exec;
    CHECK_EQ(format_permissions(rwxr_xr_x, true, false), std::string("drwxr-xr-x"));

    const auto rw_r_r =
        fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read |
        fs::perms::others_read;
    CHECK_EQ(format_permissions(rw_r_r, false, false), std::string("-rw-r--r--"));
    CHECK_EQ(format_permissions(rwxr_xr_x, false, true), std::string("lrwxr-xr-x"));
}

void test_directory_listing_and_sorting_modes() {
    TempSandbox sb;
    fs::create_directories(sb.root() / "zeta_dir");
    fs::create_directories(sb.root() / "alpha_dir");
    sb.write_text("b_small.txt", "12");
    sb.write_text("a_large.bin", std::string(400, 'X'));
    sb.write_text("c_medium.cpp", std::string(100, 'Y'));

    // Name ascending, dirs_first = true
    ListOptions opts;
    opts.include_parent_entry = false;
    opts.dirs_first = true;
    opts.sort_field = SortField::Name;
    opts.sort_order = SortOrder::Ascending;

    auto list = list_directory(sb.root(), opts);
    CHECK_EQ(list.size(), std::size_t{5});
    CHECK(list[0].is_directory && list[0].name == "alpha_dir");
    CHECK(list[1].is_directory && list[1].name == "zeta_dir");
    CHECK_EQ(list[2].name, std::string("a_large.bin"));
    CHECK_EQ(list[3].name, std::string("b_small.txt"));
    CHECK_EQ(list[4].name, std::string("c_medium.cpp"));

    // Size descending, dirs_first = true
    opts.sort_field = SortField::Size;
    opts.sort_order = SortOrder::Descending;
    sort_entries(list, opts);
    CHECK(list[0].is_directory && list[1].is_directory);
    CHECK_EQ(list[2].name, std::string("a_large.bin"));
    CHECK_EQ(list[3].name, std::string("c_medium.cpp"));
    CHECK_EQ(list[4].name, std::string("b_small.txt"));

    // Extension ascending, dirs_first = true
    opts.sort_field = SortField::Extension;
    opts.sort_order = SortOrder::Ascending;
    sort_entries(list, opts);
    CHECK_EQ(list[2].extension, std::string("bin"));
    CHECK_EQ(list[3].extension, std::string("cpp"));
    CHECK_EQ(list[4].extension, std::string("txt"));

    // dirs_first = false with Name ascending
    opts.dirs_first = false;
    opts.sort_field = SortField::Name;
    opts.sort_order = SortOrder::Ascending;
    sort_entries(list, opts);
    CHECK_EQ(list[0].name, std::string("a_large.bin"));
    CHECK_EQ(list[1].name, std::string("alpha_dir"));
}

void test_hidden_file_toggle() {
    TempSandbox sb;
    sb.write_text("visible.txt", "hello");
    sb.write_text(".secret_config", "token=1");

    ListOptions opts;
    opts.include_parent_entry = false;
    opts.show_hidden = false;
    auto without_hidden = list_directory(sb.root(), opts);
    CHECK_EQ(without_hidden.size(), std::size_t{1});
    CHECK_EQ(without_hidden[0].name, std::string("visible.txt"));

    opts.show_hidden = true;
    auto with_hidden = list_directory(sb.root(), opts);
    CHECK_EQ(with_hidden.size(), std::size_t{2});
}

void test_safe_mkdir_and_validation() {
    TempSandbox sb;

    auto ok = safe_mkdir(sb.root(), "projects");
    CHECK(ok.ok);
    CHECK(fs::is_directory(sb.root() / "projects"));

    auto dup = safe_mkdir(sb.root(), "projects");
    CHECK(!dup.ok);

    CHECK(!safe_mkdir(sb.root(), "").ok);
    CHECK(!safe_mkdir(sb.root(), ".").ok);
    CHECK(!safe_mkdir(sb.root(), "..").ok);
    CHECK(!safe_mkdir(sb.root(), "bad/name").ok);
}

void test_safe_copy_file_and_conflict_checks() {
    TempSandbox sb;
    const fs::path src = sb.write_text("left/hello.txt", "commander-26");
    const fs::path right_dir = sb.root() / "right";
    fs::create_directories(right_dir);

    auto first = safe_copy(src, right_dir, false);
    CHECK(first.ok);
    CHECK(fs::exists(right_dir / "hello.txt"));

    // Conflict without overwrite
    auto conflict = safe_copy(src, right_dir, false);
    CHECK(!conflict.ok);

    // Overwrite enabled
    sb.write_text("left/hello.txt", "updated-content");
    auto replaced = safe_copy(src, right_dir, true);
    CHECK(replaced.ok);

    std::ifstream in(right_dir / "hello.txt");
    std::string content;
    std::getline(in, content);
    CHECK_EQ(content, std::string("updated-content"));
}

void test_safe_copy_recursive_directory_and_self_guardrail() {
    TempSandbox sb;
    sb.write_text("src_dir/a.txt", "12345");
    sb.write_text("src_dir/sub/b.txt", "67890");
    const fs::path dst_root = sb.root() / "dst_root";
    fs::create_directories(dst_root);

    auto res = safe_copy(sb.root() / "src_dir", dst_root, false);
    CHECK(res.ok);
    CHECK(fs::exists(dst_root / "src_dir" / "a.txt"));
    CHECK(fs::exists(dst_root / "src_dir" / "sub" / "b.txt"));

    // Guardrail: refusing to copy a directory inside itself
    auto bad = safe_copy(sb.root() / "src_dir", sb.root() / "src_dir" / "sub", false);
    CHECK(!bad.ok);
}

void test_safe_move_and_rename() {
    TempSandbox sb;
    const fs::path file = sb.write_text("orig.txt", "payload");
    const fs::path renamed = sb.root() / "renamed.txt";

    auto r1 = safe_move_or_rename(file, renamed, false);
    CHECK(r1.ok);
    CHECK(!fs::exists(file));
    CHECK(fs::exists(renamed));

    const fs::path dest_dir = sb.root() / "dest";
    fs::create_directories(dest_dir);
    auto r2 = safe_move_or_rename(renamed, dest_dir, false);
    CHECK(r2.ok);
    CHECK(!fs::exists(renamed));
    CHECK(fs::exists(dest_dir / "renamed.txt"));
}

void test_safe_delete_and_guardrails() {
    TempSandbox sb;
    const fs::path f = sb.write_text("temp.txt", "bye");
    sb.write_text("tree/sub/x.txt", "1");
    sb.write_text("tree/sub/y.txt", "2");

    CHECK(safe_delete(f).ok);
    CHECK(!fs::exists(f));

    CHECK(safe_delete(sb.root() / "tree").ok);
    CHECK(!fs::exists(sb.root() / "tree"));

    // Guardrails
    CHECK(!safe_delete(fs::path("")).ok);
    CHECK(!safe_delete(sb.root() / "..").ok);
    CHECK(!safe_delete(sb.root().root_path()).ok);
}

void test_recursive_directory_size() {
    TempSandbox sb;
    sb.write_text("calc/one.bin", std::string(100, 'A'));
    sb.write_text("calc/nested/two.bin", std::string(250, 'B'));
    sb.write_text("calc/nested/deep/three.bin", std::string(50, 'C'));

    const auto stats = compute_directory_size(sb.root() / "calc");
    CHECK_EQ(stats.total_bytes, std::uintmax_t{400});
    CHECK_EQ(stats.file_count, std::size_t{3});
    CHECK_EQ(stats.dir_count, std::size_t{2});
    CHECK_EQ(stats.error_count, std::size_t{0});
}

void test_render_tree_output() {
    TempSandbox sb;
    sb.write_text("root/dir_a/file1.txt", "abcd");
    sb.write_text("root/file2.txt", "ef");

    const std::string tree = render_tree(sb.root() / "root", 3, 100, false);
    CHECK(tree.find("dir_a/") != std::string::npos);
    CHECK(tree.find("file1.txt") != std::string::npos);
    CHECK(tree.find("file2.txt") != std::string::npos);
    CHECK(tree.find("1 directories, 2 files") != std::string::npos);
}

void test_text_viewer_and_syntax_tokenization() {
    TempSandbox sb;
    const fs::path cpp = sb.write_text(
        "sample.cpp",
        "#include <iostream>\n"
        "// Greeting function\n"
        "int main() {\n"
        "    const int x = 42;\n"
        "    return x;\n"
        "}\n");

    const auto doc = load_file_for_inspection(cpp);
    CHECK(doc.ok());
    CHECK(!doc.is_binary);
    CHECK_EQ(doc.language_hint, std::string("C/C++"));
    CHECK_EQ(doc.lines.size(), std::size_t{6});

    const auto slice = slice_text_lines(doc, 0, 4);
    CHECK_EQ(slice.size(), std::size_t{4});
    CHECK_EQ(slice[0].line_number, std::size_t{1});
    CHECK_EQ(slice[0].segments[0].kind, SyntaxKind::Preprocessor);
    CHECK_EQ(slice[1].segments[0].kind, SyntaxKind::Comment);

    bool found_keyword = false;
    bool found_number = false;
    for (const auto& seg : slice[3].segments) {
        if (seg.kind == SyntaxKind::Keyword && seg.text == "const") {
            found_keyword = true;
        }
        if (seg.kind == SyntaxKind::Number && seg.text == "42") {
            found_number = true;
        }
    }
    CHECK(found_keyword);
    CHECK(found_number);
}

void test_hex_dump_exact_formatting() {
    const std::vector<std::uint8_t> bytes = {
        0x4D, 0x5A, 0x00, 0x01, 0x7F, 0x20, 0x41, 0x42,
        0x43, 0x44, 0x0A, 0x0D, 0xFF, 0x30, 0x39, 0x7E,
        0xDE, 0xAD, 0xBE, 0xEF,
    };

    CHECK(detect_binary_bytes(bytes));
    CHECK_EQ(hex_row_count(bytes.size()), std::size_t{2});

    const auto rows = slice_hex_rows(bytes, 0, 4);
    CHECK_EQ(rows.size(), std::size_t{2});

    const std::string expected_row0 =
        "00000000 | 4D 5A 00 01 7F 20 41 42  43 44 0A 0D FF 30 39 7E | MZ... ABCD...09~";
    CHECK_EQ(rows[0].formatted, expected_row0);

    const std::string expected_row1 =
        "00000010 | DE AD BE EF                                      | ....";
    CHECK_EQ(rows[1].formatted, expected_row1);
}

void test_utf8_helpers() {
    const std::string s = "Привет─世界";
    CHECK_EQ(utf8_codepoint_count(s), std::size_t{9});
    CHECK_EQ(utf8_truncate(s, 6), std::string("Привет"));
    const auto glyphs = utf8_split_glyphs(s);
    CHECK_EQ(glyphs.size(), std::size_t{9});
    CHECK_EQ(glyphs[6], std::string("─"));
}

void test_git_status_parsers_and_head_reader() {
    CHECK_EQ(parse_git_head_content("ref: refs/heads/main\n"), std::string("main"));
    CHECK_EQ(
        parse_git_head_content("ref: refs/heads/feat/dual-pane\r\n"),
        std::string("feat/dual-pane"));
    CHECK_EQ(
        parse_git_head_content("0123456789abcdef0123456789abcdef01234567"),
        std::string("@0123456"));

    const auto m = parse_git_porcelain_line(" M src/ui.cpp");
    CHECK(m.has_value() && m->first == "src/ui.cpp" && m->second == GitBadge::Modified);

    const auto a = parse_git_porcelain_line("A  include/new.hpp");
    CHECK(a.has_value() && a->first == "include/new.hpp" && a->second == GitBadge::Added);

    const auto u = parse_git_porcelain_line("?? notes.txt");
    CHECK(u.has_value() && u->first == "notes.txt" && u->second == GitBadge::Untracked);

    const auto c = parse_git_porcelain_line("UU conflict.cpp");
    CHECK(c.has_value() && c->first == "conflict.cpp" && c->second == GitBadge::Conflict);

    const auto r = parse_git_porcelain_line("R  old.cpp -> new.cpp");
    CHECK(r.has_value() && r->first == "new.cpp" && r->second == GitBadge::Renamed);

    // Real .git/HEAD directory check without requiring git binary
    TempSandbox sb;
    sb.write_text("repo/.git/HEAD", "ref: refs/heads/release-26\n");
    fs::create_directories(sb.root() / "repo/sub");
    const auto repo_state = inspect_git_repo(sb.root() / "repo/sub", false);
    CHECK(repo_state.in_repo);
    CHECK_EQ(repo_state.branch, std::string("release-26"));
}

void test_bookmarks_persistence() {
    TempSandbox sb;
    const fs::path store_file = sb.root() / ".commander26-bookmarks";

    BookmarkStore store(store_file);
    CHECK(store.add_or_update("work", sb.root() / "work"));
    CHECK(store.add_or_update("docs", sb.root() / "docs"));
    CHECK(store.add_or_update("work", sb.root() / "work-v2"));
    CHECK_EQ(store.items().size(), std::size_t{2});
    CHECK(store.save());

    BookmarkStore reloaded(store_file);
    CHECK(reloaded.load());
    CHECK_EQ(reloaded.items().size(), std::size_t{2});
    const auto found = reloaded.find("work");
    CHECK(found.has_value());
    CHECK_EQ(path_to_utf8(found->path), path_to_utf8(sb.root() / "work-v2"));

    CHECK(reloaded.remove("docs"));
    CHECK(!reloaded.remove("nonexistent"));
    CHECK(reloaded.save());

    BookmarkStore reloaded2(store_file);
    CHECK(reloaded2.load());
    CHECK_EQ(reloaded2.items().size(), std::size_t{1});
}

void test_themes_cycling_and_parsing() {
    CHECK_EQ(next_theme(ThemeId::ClassicNC), ThemeId::Obsidian26);
    CHECK_EQ(next_theme(ThemeId::Obsidian26), ThemeId::AmberCRT);
    CHECK_EQ(next_theme(ThemeId::AmberCRT), ThemeId::ClassicNC);

    CHECK(parse_theme_id("classic-nc") == ThemeId::ClassicNC);
    CHECK(parse_theme_id("obsidian-26") == ThemeId::Obsidian26);
    CHECK(parse_theme_id("amber-crt") == ThemeId::AmberCRT);
    CHECK(!parse_theme_id("unknown-theme").has_value());
}

void test_screen_buffer_render_80x24() {
    TempSandbox sb;
    sb.write_text("left/readme.md", "# Hello\n");
    sb.write_text("right/main.cpp", "int main() {}\n");

    CommanderApp app(
        sb.root() / "left",
        sb.root() / "right",
        ThemeId::ClassicNC,
        sb.root() / "bm.txt",
        false);

    ScreenBuffer buf(80, 24);
    app.render(buf);
    const std::string text = buf.to_plain_text();

    CHECK(text.find("COMMANDER-26") != std::string::npos);
    CHECK(text.find("╔") != std::string::npos); // Active pane double border
    CHECK(text.find("┌") != std::string::npos); // Inactive pane single border
    CHECK(text.find("readme.md") != std::string::npos);
    CHECK(text.find("main.cpp") != std::string::npos);
    CHECK(text.find("F1") != std::string::npos);
    CHECK(text.find("F10") != std::string::npos);
}

void test_screen_buffer_render_120x40_and_diff_ansi() {
    TempSandbox sb;
    sb.write_text("p1/alpha.cpp", "int a = 1;\n");
    sb.write_text("p1/beta.cpp", "int b = 2;\n");

    CommanderApp app(
        sb.root() / "p1",
        sb.root() / "p1",
        ThemeId::Obsidian26,
        sb.root() / "bm.txt",
        false);

    ScreenBuffer frame1(120, 40);
    app.render(frame1);
    const std::string full_ansi = frame1.render_ansi(nullptr);
    CHECK(full_ansi.find("\x1b[?2026h") != std::string::npos);
    CHECK(full_ansi.find("\x1b[?2026l") != std::string::npos);
    CHECK(full_ansi.find(";38;2;") != std::string::npos);
    CHECK(full_ansi.find(";48;2;") != std::string::npos);

    // Move cursor down once and verify diff ANSI is substantially smaller than full redraw
    CHECK(app.handle_event(KeyEvent{KeyCode::Down}, {120, 40}));
    ScreenBuffer frame2(120, 40);
    app.render(frame2);
    const std::string diff_ansi = frame2.render_ansi(&frame1);
    CHECK(diff_ansi.size() < full_ansi.size() / 4);
}

void test_app_interactive_workflow_state_machine() {
    TempSandbox sb;
    sb.write_text("workspace/notes.txt", "Line 1\nLine 2\n");
    sb.write_text("workspace/binary.dat", std::string("\x7F" "ELF\x00\x01\x02", 7));
    fs::create_directories(sb.root() / "other");

    CommanderApp app(
        sb.root() / "workspace",
        sb.root() / "other",
        ThemeId::ClassicNC,
        sb.root() / "bm.txt",
        false);

    // Switch pane with Tab
    CHECK_EQ(app.active_pane_index(), 0);
    CHECK(app.handle_event(KeyEvent{KeyCode::Tab}));
    CHECK_EQ(app.active_pane_index(), 1);
    CHECK(app.handle_event(KeyEvent{KeyCode::Tab}));
    CHECK_EQ(app.active_pane_index(), 0);

    // Live fuzzy filter '/' -> type "not" -> Enter
    CHECK(app.handle_event(KeyEvent{KeyCode::Char, U'/'}));
    CHECK(app.left_pane().filter_active);
    CHECK(app.handle_event(KeyEvent{KeyCode::Char, U'n'}));
    CHECK(app.handle_event(KeyEvent{KeyCode::Char, U'o'}));
    CHECK(app.handle_event(KeyEvent{KeyCode::Char, U't'}));
    CHECK(app.handle_event(KeyEvent{KeyCode::Enter}));
    CHECK_EQ(app.left_pane().visible_indices.size(), std::size_t{1});
    CHECK_EQ(app.left_pane().current_entry()->name, std::string("notes.txt"));

    // Open F3 viewer, toggle to Hex mode with 'h', render modal, close with Esc
    CHECK(app.handle_event(KeyEvent{KeyCode::F3}));
    CHECK_EQ(app.modal().kind, ModalKind::Viewer);
    CHECK(!app.modal().hex_mode);
    CHECK(app.handle_event(KeyEvent{KeyCode::Char, U'h'}));
    CHECK(app.modal().hex_mode);
    ScreenBuffer modal_buf(100, 30);
    app.render(modal_buf);
    CHECK(modal_buf.to_plain_text().find("HEX-DUMP") != std::string::npos);
    CHECK(app.handle_event(KeyEvent{KeyCode::Escape}));
    CHECK_EQ(app.modal().kind, ModalKind::None);

    // Switch theme via F9
    CHECK(app.handle_event(KeyEvent{KeyCode::F9}));
    CHECK_EQ(app.theme_id(), ThemeId::Obsidian26);

    // Create directory via F7 prompt
    CHECK(app.handle_event(KeyEvent{KeyCode::F7}));
    CHECK_EQ(app.modal().kind, ModalKind::PromptMkdir);
    for (char c : std::string_view("created_dir")) {
        CHECK(app.handle_event(KeyEvent{KeyCode::Char, static_cast<char32_t>(c)}));
    }
    CHECK(app.handle_event(KeyEvent{KeyCode::Enter}));
    CHECK(fs::is_directory(sb.root() / "workspace" / "created_dir"));

    // Quit via F10
    CHECK(!app.handle_event(KeyEvent{KeyCode::F10}));
}

void test_filter_excludes_hidden_selection_from_delete() {
    TempSandbox sb;
    sb.write_text("dir/a.txt", "alpha");
    sb.write_text("dir/b.txt", "beta");
    sb.write_text("dir/c.txt", "gamma");
    fs::create_directories(sb.root() / "other");

    CommanderApp app(
        sb.root() / "dir",
        sb.root() / "other",
        ThemeId::ClassicNC,
        sb.root() / "bm.txt",
        false);

    // Select b.txt and c.txt using Space while moving down past .. and a.txt
    // Ensure we select by navigating to b.txt and c.txt
    for (std::size_t i = 0; i < app.left_pane().visible_indices.size(); ++i) {
        const auto* cur = app.left_pane().current_entry();
        if (cur && (cur->name == "b.txt" || cur->name == "c.txt")) {
            CHECK(app.handle_event(KeyEvent{KeyCode::Space}));
        } else {
            CHECK(app.handle_event(KeyEvent{KeyCode::Down}));
        }
    }
    CHECK_EQ(app.left_pane().selected_names.size(), std::size_t{2});

    // Apply filter 'a' -> only a.txt is visible, b.txt and c.txt are hidden
    CHECK(app.handle_event(KeyEvent{KeyCode::Char, U'/'}));
    CHECK(app.handle_event(KeyEvent{KeyCode::Char, U'a'}));
    CHECK(app.handle_event(KeyEvent{KeyCode::Enter}));
    CHECK_EQ(app.left_pane().hidden_selected_count(), std::size_t{2});

    // Pressing F8 must NOT include hidden b.txt or c.txt
    CHECK(app.handle_event(KeyEvent{KeyCode::F8}));
    CHECK_EQ(app.modal().kind, ModalKind::None);
    CHECK(fs::exists(sb.root() / "dir/b.txt"));
    CHECK(fs::exists(sb.root() / "dir/c.txt"));
}

void test_cli_inspect_text_and_hex() {
    TempSandbox sb;
    const fs::path txt = sb.write_text("hello.py", "def greet():\n    return 'hi'\n");
    const fs::path bin = sb.write_bytes("blob.bin", {0xCA, 0xFE, 0xBA, 0xBE, 0x00, 0x41, 0x42});

    std::ostringstream out_txt;
    std::ostringstream err_txt;
    CHECK_EQ(run_cli_inspect(txt, false, 20, 0, out_txt, err_txt), 0);
    CHECK(out_txt.str().find("Mode: TEXT") != std::string::npos);
    CHECK(out_txt.str().find("def greet():") != std::string::npos);

    std::ostringstream out_hex;
    std::ostringstream err_hex;
    CHECK_EQ(run_cli_inspect(bin, true, 20, 0, out_hex, err_hex), 0);
    CHECK(out_hex.str().find("Mode: HEX-DUMP") != std::string::npos);
    CHECK(out_hex.str().find("CA FE BA BE 00 41 42") != std::string::npos);
    CHECK(out_hex.str().find("| .....AB") != std::string::npos);
}

void test_cli_fuzzy_tree_and_version() {
    TempSandbox sb;
    sb.write_text("src/terminal_io.cpp", "// io");
    sb.write_text("docs/guide.md", "# guide");

    std::ostringstream out_f;
    std::ostringstream err_f;
    CHECK_EQ(run_cli_fuzzy(sb.root(), "termio", 10, out_f, err_f), 0);
    CHECK(out_f.str().find("terminal_io.cpp") != std::string::npos);

    std::ostringstream out_t;
    std::ostringstream err_t;
    CHECK_EQ(run_cli_tree(sb.root(), 3, false, out_t, err_t), 0);
    CHECK(out_t.str().find("guide.md") != std::string::npos);

    std::ostringstream out_v;
    print_cli_version(out_v);
    CHECK(out_v.str().find("commander-26 v1.0.0") != std::string::npos);

    std::ostringstream out_h;
    print_cli_help(out_h);
    CHECK(out_h.str().find("--inspect") != std::string::npos);
    CHECK(out_h.str().find("--fuzzy") != std::string::npos);
}

} // namespace

int main() {
    struct TestCase {
        const char* name;
        std::function<void()> fn;
    };

    const std::vector<TestCase> tests = {
        {"fuzzy_basics_and_case_insensitivity", test_fuzzy_basics_and_case_insensitivity},
        {"fuzzy_scoring_and_ranking_order", test_fuzzy_scoring_and_ranking_order},
        {"fuzzy_word_boundary_and_camelcase_positions", test_fuzzy_word_boundary_and_camelcase_positions},
        {"fuzzy_filter_entries_and_quick_jump", test_fuzzy_filter_entries_and_quick_jump},
        {"formatters_size_and_permissions", test_formatters_size_and_permissions},
        {"directory_listing_and_sorting_modes", test_directory_listing_and_sorting_modes},
        {"hidden_file_toggle", test_hidden_file_toggle},
        {"safe_mkdir_and_validation", test_safe_mkdir_and_validation},
        {"safe_copy_file_and_conflict_checks", test_safe_copy_file_and_conflict_checks},
        {"safe_copy_recursive_directory_and_self_guardrail", test_safe_copy_recursive_directory_and_self_guardrail},
        {"safe_move_and_rename", test_safe_move_and_rename},
        {"safe_delete_and_guardrails", test_safe_delete_and_guardrails},
        {"recursive_directory_size", test_recursive_directory_size},
        {"render_tree_output", test_render_tree_output},
        {"text_viewer_and_syntax_tokenization", test_text_viewer_and_syntax_tokenization},
        {"hex_dump_exact_formatting", test_hex_dump_exact_formatting},
        {"utf8_helpers", test_utf8_helpers},
        {"git_status_parsers_and_head_reader", test_git_status_parsers_and_head_reader},
        {"bookmarks_persistence", test_bookmarks_persistence},
        {"themes_cycling_and_parsing", test_themes_cycling_and_parsing},
        {"screen_buffer_render_80x24", test_screen_buffer_render_80x24},
        {"screen_buffer_render_120x40_and_diff_ansi", test_screen_buffer_render_120x40_and_diff_ansi},
        {"app_interactive_workflow_state_machine", test_app_interactive_workflow_state_machine},
        {"filter_excludes_hidden_selection_from_delete", test_filter_excludes_hidden_selection_from_delete},
        {"cli_inspect_text_and_hex", test_cli_inspect_text_and_hex},
        {"cli_fuzzy_tree_and_version", test_cli_fuzzy_tree_and_version},
    };

    std::size_t passed = 0;
    std::size_t failed = 0;

    for (const auto& tc : tests) {
        try {
            tc.fn();
            std::cout << "[PASS] " << tc.name << "\n";
            ++passed;
        } catch (const std::exception& ex) {
            std::cerr << "[FAIL] " << tc.name << " -> " << ex.what() << "\n";
            ++failed;
        } catch (...) {
            std::cerr << "[FAIL] " << tc.name << " -> unknown exception\n";
            ++failed;
        }
    }

    std::cout << "\nSummary: " << passed << "/" << tests.size() << " tests passed";
    if (failed > 0) {
        std::cout << " (" << failed << " failed)";
    }
    std::cout << "\n";
    return failed == 0 ? 0 : 1;
}
