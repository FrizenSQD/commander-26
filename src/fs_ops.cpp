#include "commander26/model.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <format>
#include <ranges>
#include <sstream>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace commander26 {

namespace fs = std::filesystem;

namespace {

std::time_t file_time_to_time_t(fs::file_time_type ftime) noexcept {
    try {
        const auto now_file = fs::file_time_type::clock::now();
        const auto now_sys = std::chrono::system_clock::now();
        const auto sys_tp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            ftime - now_file + now_sys);
        return std::chrono::system_clock::to_time_t(sys_tp);
    } catch (...) {
        return 0;
    }
}

bool is_windows_hidden_file(const fs::path& p) noexcept {
#ifdef _WIN32
    const DWORD attrs = GetFileAttributesW(p.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        return (attrs & FILE_ATTRIBUTE_HIDDEN) != 0;
    }
#else
    (void)p;
#endif
    return false;
}

bool has_executable_extension(std::string_view ext) noexcept {
    return ext == "exe" || ext == "bat" || ext == "cmd" || ext == "ps1" || ext == "com" ||
           ext == "sh";
}

bool is_path_inside_or_equal(const fs::path& candidate, const fs::path& ancestor) {
    std::error_code ec1;
    std::error_code ec2;
    const fs::path c = fs::weakly_canonical(candidate, ec1);
    const fs::path a = fs::weakly_canonical(ancestor, ec2);
    if (ec1 || ec2) {
        return false;
    }
    auto ait = a.begin();
    auto cit = c.begin();
    for (; ait != a.end(); ++ait, ++cit) {
        if (cit == c.end() || *ait != *cit) {
            return false;
        }
    }
    return true;
}

bool is_filesystem_root(const fs::path& p) {
    std::error_code ec;
    const fs::path norm = fs::weakly_canonical(p, ec);
    const fs::path& target = ec ? p : norm;
    if (target.empty()) {
        return true;
    }
    const fs::path parent = target.parent_path();
    return parent.empty() || parent == target;
}

bool is_valid_single_name(std::string_view name) noexcept {
    if (name.empty() || name == "." || name == "..") {
        return false;
    }
    for (unsigned char c : name) {
        if (c < 0x20 || c == '/' || c == '\\') {
            return false;
        }
#ifdef _WIN32
        if (c == '<' || c == '>' || c == ':' || c == '"' || c == '|' || c == '?' || c == '*') {
            return false;
        }
#endif
    }
    return true;
}

void render_tree_recursive(
    const fs::path& dir,
    const std::string& prefix,
    std::size_t depth,
    std::size_t max_depth,
    std::size_t max_entries,
    bool show_hidden,
    std::size_t& emitted,
    std::size_t& dir_count,
    std::size_t& file_count,
    std::uintmax_t& total_bytes,
    std::ostringstream& out) {
    if (depth >= max_depth || emitted >= max_entries) {
        return;
    }

    ListOptions opts;
    opts.show_hidden = show_hidden;
    opts.include_parent_entry = false;
    opts.dirs_first = true;
    opts.sort_field = SortField::Name;
    opts.sort_order = SortOrder::Ascending;

    auto entries = list_directory(dir, opts);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (emitted >= max_entries) {
            out << prefix << "└── ... (truncated)\n";
            return;
        }
        const auto& entry = entries[i];
        const bool is_last = (i + 1 == entries.size());
        const std::string_view branch = is_last ? "└── " : "├── ";
        const std::string child_prefix = prefix + (is_last ? "    " : "│   ");

        ++emitted;
        if (entry.is_directory) {
            ++dir_count;
            out << prefix << branch << entry.name << "/\n";
            if (!entry.is_symlink) {
                render_tree_recursive(
                    entry.full_path,
                    child_prefix,
                    depth + 1,
                    max_depth,
                    max_entries,
                    show_hidden,
                    emitted,
                    dir_count,
                    file_count,
                    total_bytes,
                    out);
            }
        } else {
            ++file_count;
            total_bytes += entry.size;
            out << prefix << branch << entry.name << " (" << format_size(entry.size) << ")\n";
        }
    }
}

} // namespace

std::string path_to_utf8(const fs::path& p) {
    const std::u8string u8 = p.u8string();
    std::string out;
    out.reserve(u8.size());
    for (char8_t ch : u8) {
        out.push_back(static_cast<char>(ch));
    }
    return out;
}

fs::path utf8_to_path(std::string_view utf8) {
    std::u8string u8;
    u8.reserve(utf8.size());
    for (char ch : utf8) {
        u8.push_back(static_cast<char8_t>(static_cast<unsigned char>(ch)));
    }
    return fs::path(u8);
}

std::string to_lower_ascii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

bool is_hidden_name(std::string_view name) {
    return !name.empty() && name.front() == '.' && name != "." && name != "..";
}

std::string format_size(std::uintmax_t bytes) {
    constexpr std::array<std::string_view, 5> kUnits = {"B", "KiB", "MiB", "GiB", "TiB"};
    if (bytes < 1024) {
        return std::format("{} B", bytes);
    }
    double value = static_cast<double>(bytes);
    std::size_t unit = 0;
    while (value >= 1024.0 && unit + 1 < kUnits.size()) {
        value /= 1024.0;
        ++unit;
    }
    if (value >= 100.0) {
        return std::format("{:.0f} {}", value, kUnits[unit]);
    }
    return std::format("{:.1f} {}", value, kUnits[unit]);
}

std::string format_permissions(fs::perms p, bool is_dir, bool is_symlink) {
    std::string out(10, '-');
    if (is_symlink) {
        out[0] = 'l';
    } else if (is_dir) {
        out[0] = 'd';
    }
    auto bit = [p](fs::perms flag, char ch) { return (p & flag) != fs::perms::none ? ch : '-'; };
    out[1] = bit(fs::perms::owner_read, 'r');
    out[2] = bit(fs::perms::owner_write, 'w');
    out[3] = bit(fs::perms::owner_exec, 'x');
    out[4] = bit(fs::perms::group_read, 'r');
    out[5] = bit(fs::perms::group_write, 'w');
    out[6] = bit(fs::perms::group_exec, 'x');
    out[7] = bit(fs::perms::others_read, 'r');
    out[8] = bit(fs::perms::others_write, 'w');
    out[9] = bit(fs::perms::others_exec, 'x');
    return out;
}

std::string format_timestamp(std::time_t t) {
    if (t <= 0) {
        return "---- -- -- --:--";
    }
    std::tm tm_buf{};
#ifdef _WIN32
    if (localtime_s(&tm_buf, &t) != 0) {
        return "---- -- -- --:--";
    }
#else
    if (localtime_r(&t, &tm_buf) == nullptr) {
        return "---- -- -- --:--";
    }
#endif
    return std::format(
        "{:04d}-{:02d}-{:02d} {:02d}:{:02d}",
        tm_buf.tm_year + 1900,
        tm_buf.tm_mon + 1,
        tm_buf.tm_mday,
        tm_buf.tm_hour,
        tm_buf.tm_min);
}

std::string_view sort_field_label(SortField field) noexcept {
    switch (field) {
        case SortField::Name:
            return "Name";
        case SortField::Size:
            return "Size";
        case SortField::Modified:
            return "Date";
        case SortField::Extension:
            return "Ext";
    }
    return "Name";
}

SortField next_sort_field(SortField field) noexcept {
    switch (field) {
        case SortField::Name:
            return SortField::Size;
        case SortField::Size:
            return SortField::Modified;
        case SortField::Modified:
            return SortField::Extension;
        case SortField::Extension:
            return SortField::Name;
    }
    return SortField::Name;
}

std::vector<FileEntry> list_directory(
    const fs::path& dir,
    const ListOptions& opts,
    std::string* error_out) {
    std::vector<FileEntry> result;
    if (error_out) {
        error_out->clear();
    }

    std::error_code ec;
    const fs::path canonical_dir = fs::weakly_canonical(dir, ec);
    const fs::path target_dir = ec ? dir : canonical_dir;

    if (!fs::exists(target_dir, ec) || !fs::is_directory(target_dir, ec)) {
        if (error_out) {
            *error_out = "Directory does not exist or is not accessible: " + path_to_utf8(dir);
        }
        return result;
    }

    if (opts.include_parent_entry) {
        const fs::path parent = target_dir.parent_path();
        if (!parent.empty() && parent != target_dir) {
            FileEntry up;
            up.name = "..";
            up.full_path = parent;
            up.is_directory = true;
            up.is_parent = true;
            result.push_back(std::move(up));
        }
    }

    fs::directory_iterator it(target_dir, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        if (error_out) {
            *error_out = "Cannot read directory: " + ec.message();
        }
        return result;
    }

    for (const auto& dirent : it) {
        FileEntry entry;
        entry.full_path = dirent.path();
        entry.name = path_to_utf8(dirent.path().filename());
        entry.is_hidden = is_hidden_name(entry.name) || is_windows_hidden_file(entry.full_path);

        if (!opts.show_hidden && entry.is_hidden) {
            continue;
        }

        std::error_code st_ec;
        const fs::file_status sym_st = dirent.symlink_status(st_ec);
        entry.is_symlink = !st_ec && fs::is_symlink(sym_st);

        std::error_code target_ec;
        const fs::file_status st = dirent.status(target_ec);
        if (!target_ec) {
            entry.is_directory = fs::is_directory(st);
            entry.permissions = st.permissions();
        } else {
            entry.is_readable = false;
            entry.permissions = sym_st.permissions();
        }

        if (!entry.is_directory) {
            std::error_code sz_ec;
            const auto sz = dirent.file_size(sz_ec);
            entry.size = sz_ec ? 0 : sz;

            const std::string ext_raw = path_to_utf8(entry.full_path.extension());
            if (ext_raw.size() > 1 && ext_raw.front() == '.') {
                entry.extension = to_lower_ascii(std::string_view(ext_raw).substr(1));
            }
            const bool posix_exec = (entry.permissions & fs::perms::owner_exec) != fs::perms::none;
            entry.is_executable = posix_exec || has_executable_extension(entry.extension);
        }

        std::error_code tm_ec;
        const auto mtime = dirent.last_write_time(tm_ec);
        if (!tm_ec) {
            entry.modified = file_time_to_time_t(mtime);
        }

        result.push_back(std::move(entry));
    }

    sort_entries(result, opts);
    return result;
}

void sort_entries(std::vector<FileEntry>& entries, const ListOptions& opts) {
    std::ranges::sort(entries, [&opts](const FileEntry& a, const FileEntry& b) {
        if (a.is_parent != b.is_parent) {
            return a.is_parent;
        }
        if (opts.dirs_first && a.is_directory != b.is_directory) {
            return a.is_directory;
        }

        int cmp = 0;
        switch (opts.sort_field) {
            case SortField::Name: {
                const std::string la = to_lower_ascii(a.name);
                const std::string lb = to_lower_ascii(b.name);
                cmp = la.compare(lb);
                if (cmp == 0) {
                    cmp = a.name.compare(b.name);
                }
                break;
            }
            case SortField::Size: {
                if (a.size < b.size) {
                    cmp = -1;
                } else if (a.size > b.size) {
                    cmp = 1;
                }
                break;
            }
            case SortField::Modified: {
                if (a.modified < b.modified) {
                    cmp = -1;
                } else if (a.modified > b.modified) {
                    cmp = 1;
                }
                break;
            }
            case SortField::Extension: {
                cmp = a.extension.compare(b.extension);
                break;
            }
        }

        if (cmp == 0) {
            const std::string la = to_lower_ascii(a.name);
            const std::string lb = to_lower_ascii(b.name);
            cmp = la.compare(lb);
            if (cmp == 0) {
                cmp = a.name.compare(b.name);
            }
        }

        return opts.sort_order == SortOrder::Ascending ? (cmp < 0) : (cmp > 0);
    });
}

DiskSpaceInfo query_disk_space(const fs::path& dir) {
    DiskSpaceInfo info;
    std::error_code ec;
    const fs::space_info sp = fs::space(dir, ec);
    if (!ec) {
        info.capacity = sp.capacity;
        info.free = sp.free;
        info.available = sp.available;
        info.valid = true;
    }
    return info;
}

DirSizeStats compute_directory_size(const fs::path& target, std::size_t max_entries) {
    DirSizeStats stats;
    std::error_code ec;
    if (!fs::exists(target, ec)) {
        ++stats.error_count;
        return stats;
    }

    if (!fs::is_directory(target, ec)) {
        stats.file_count = 1;
        const auto sz = fs::file_size(target, ec);
        if (ec) {
            ++stats.error_count;
        } else {
            stats.total_bytes = sz;
        }
        return stats;
    }

    fs::recursive_directory_iterator it(
        target, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        ++stats.error_count;
        return stats;
    }

    std::size_t visited = 0;
    for (const fs::recursive_directory_iterator end; it != end;) {
        if (visited >= max_entries) {
            stats.truncated = true;
            break;
        }
        ++visited;

        std::error_code entry_ec;
        const fs::file_status sym_st = it->symlink_status(entry_ec);
        if (entry_ec) {
            ++stats.error_count;
        } else if (fs::is_symlink(sym_st)) {
            ++stats.file_count;
        } else if (fs::is_directory(sym_st)) {
            ++stats.dir_count;
        } else if (fs::is_regular_file(sym_st)) {
            ++stats.file_count;
            std::error_code sz_ec;
            const auto sz = it->file_size(sz_ec);
            if (sz_ec) {
                ++stats.error_count;
            } else {
                stats.total_bytes += sz;
            }
        }

        std::error_code inc_ec;
        it.increment(inc_ec);
        if (inc_ec) {
            ++stats.error_count;
            break;
        }
    }

    return stats;
}

OpResult safe_copy(const fs::path& src, const fs::path& dest_dir, bool overwrite) {
    std::error_code ec;
    if (!fs::exists(src, ec)) {
        return OpResult::failure("Source does not exist: " + path_to_utf8(src));
    }
    if (!fs::exists(dest_dir, ec) || !fs::is_directory(dest_dir, ec)) {
        return OpResult::failure("Destination is not a directory: " + path_to_utf8(dest_dir));
    }

    const fs::path target = dest_dir / src.filename();
    if (fs::equivalent(src, target, ec) && !ec) {
        return OpResult::failure("Source and destination are identical");
    }

    if (fs::is_directory(src, ec) && is_path_inside_or_equal(target, src)) {
        return OpResult::failure("Cannot copy a directory inside itself");
    }

    if (fs::exists(target, ec) && !overwrite) {
        return OpResult::failure("Target already exists: " + path_to_utf8(target.filename()));
    }

    const auto copy_opts = fs::copy_options::recursive |
                           (overwrite ? fs::copy_options::overwrite_existing
                                      : fs::copy_options::none) |
                           fs::copy_options::copy_symlinks;

    if (fs::is_directory(src, ec) && !fs::is_symlink(src, ec)) {
        fs::create_directories(target, ec);
        if (ec) {
            return OpResult::failure("Failed to create target directory: " + ec.message());
        }
        fs::copy(src, target, copy_opts, ec);
        if (ec) {
            return OpResult::failure("Copy failed: " + ec.message());
        }
        const auto stats = compute_directory_size(target);
        return OpResult::success(
            std::format(
                "Copied directory '{}' ({} files)",
                path_to_utf8(src.filename()),
                stats.file_count),
            stats.file_count + 1);
    }

    fs::copy_file(
        src,
        target,
        overwrite ? fs::copy_options::overwrite_existing : fs::copy_options::none,
        ec);
    if (ec) {
        return OpResult::failure("Copy failed: " + ec.message());
    }
    return OpResult::success(std::format("Copied '{}'", path_to_utf8(src.filename())), 1);
}

OpResult safe_move_or_rename(const fs::path& src, const fs::path& dest, bool overwrite) {
    std::error_code ec;
    if (!fs::exists(src, ec)) {
        return OpResult::failure("Source does not exist: " + path_to_utf8(src));
    }
    if (dest.empty()) {
        return OpResult::failure("Destination path cannot be empty");
    }

    fs::path target = dest;
    if (fs::exists(dest, ec) && fs::is_directory(dest, ec)) {
        std::error_code eq_ec;
        if (!fs::equivalent(src, dest, eq_ec) || eq_ec) {
            target = dest / src.filename();
        }
    }

    {
        std::error_code eq_ec;
        if (fs::exists(target, eq_ec) && fs::equivalent(src, target, eq_ec) && !eq_ec) {
            return OpResult::failure("Source and destination are identical");
        }
    }

    if (fs::is_directory(src, ec) && is_path_inside_or_equal(target, src)) {
        return OpResult::failure("Cannot move a directory inside itself");
    }

    if (fs::exists(target, ec)) {
        if (!overwrite) {
            return OpResult::failure("Destination already exists: " + path_to_utf8(target));
        }
        fs::remove_all(target, ec);
        if (ec) {
            return OpResult::failure("Failed to replace existing target: " + ec.message());
        }
    }

    fs::rename(src, target, ec);
    if (!ec) {
        return OpResult::success(
            std::format("Moved '{}' -> '{}'", path_to_utf8(src.filename()), path_to_utf8(target)),
            1);
    }

    // Cross-device fallback: copy to target then remove source
    const fs::path parent = target.parent_path();
    if (!parent.empty() && !fs::exists(parent, ec)) {
        return OpResult::failure("Target parent directory does not exist: " + path_to_utf8(parent));
    }

    ec.clear();
    const auto copy_opts = fs::copy_options::recursive | fs::copy_options::overwrite_existing |
                           fs::copy_options::copy_symlinks;
    fs::copy(src, target, copy_opts, ec);
    if (ec) {
        return OpResult::failure("Move failed during fallback copy: " + ec.message());
    }
    fs::remove_all(src, ec);
    if (ec) {
        return OpResult::failure("Moved copy created, but failed removing source: " + ec.message());
    }
    return OpResult::success(
        std::format("Moved '{}' -> '{}'", path_to_utf8(src.filename()), path_to_utf8(target)), 1);
}

OpResult safe_mkdir(const fs::path& parent, std::string_view name) {
    if (!is_valid_single_name(name)) {
        return OpResult::failure("Invalid directory name");
    }
    std::error_code ec;
    if (!fs::exists(parent, ec) || !fs::is_directory(parent, ec)) {
        return OpResult::failure("Parent directory does not exist");
    }
    const fs::path target = parent / utf8_to_path(name);
    if (fs::exists(target, ec)) {
        return OpResult::failure("An item with that name already exists");
    }
    if (!fs::create_directory(target, ec) || ec) {
        return OpResult::failure("Failed to create directory: " + ec.message());
    }
    return OpResult::success(std::format("Created directory '{}'", name), 1);
}

OpResult safe_delete(const fs::path& target) {
    if (target.empty()) {
        return OpResult::failure("Refusing to delete an empty path");
    }
    const std::string fname = path_to_utf8(target.filename());
    if (fname == "." || fname == "..") {
        return OpResult::failure("Refusing to delete relative navigation entry");
    }
    if (is_filesystem_root(target)) {
        return OpResult::failure("Guardrail blocked deletion of filesystem root");
    }

    std::error_code ec;
    const fs::file_status sym_st = fs::symlink_status(target, ec);
    if (ec || !fs::exists(sym_st)) {
        return OpResult::failure("Target does not exist: " + path_to_utf8(target));
    }

    if (fs::is_symlink(sym_st)) {
        fs::remove(target, ec);
        if (ec) {
            return OpResult::failure("Failed to remove symlink: " + ec.message());
        }
        return OpResult::success(std::format("Deleted symlink '{}'", fname), 1);
    }

    const auto removed = fs::remove_all(target, ec);
    if (ec) {
        return OpResult::failure("Delete failed: " + ec.message());
    }
    return OpResult::success(
        std::format("Deleted '{}' ({} item{})", fname, removed, removed == 1 ? "" : "s"),
        static_cast<std::size_t>(removed));
}

std::string render_tree(
    const fs::path& root,
    std::size_t max_depth,
    std::size_t max_entries,
    bool show_hidden) {
    std::error_code ec;
    const fs::path norm = fs::weakly_canonical(root, ec);
    const fs::path target = ec ? root : norm;

    std::ostringstream out;
    out << path_to_utf8(target) << "\n";

    std::size_t emitted = 0;
    std::size_t dir_count = 0;
    std::size_t file_count = 0;
    std::uintmax_t total_bytes = 0;

    render_tree_recursive(
        target,
        "",
        0,
        max_depth,
        max_entries,
        show_hidden,
        emitted,
        dir_count,
        file_count,
        total_bytes,
        out);

    out << std::format(
        "\n{} directories, {} files, {} total\n",
        dir_count,
        file_count,
        format_size(total_bytes));
    return out.str();
}

} // namespace commander26
