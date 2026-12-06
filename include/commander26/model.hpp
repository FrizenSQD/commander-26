#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace commander26 {

enum class SortField {
    Name,
    Size,
    Modified,
    Extension,
};

enum class SortOrder {
    Ascending,
    Descending,
};

struct ListOptions {
    SortField sort_field = SortField::Name;
    SortOrder sort_order = SortOrder::Ascending;
    bool dirs_first = true;
    bool show_hidden = false;
    bool include_parent_entry = true;
};

struct FileEntry {
    std::string name;
    std::filesystem::path full_path;
    std::string extension;
    std::uintmax_t size = 0;
    std::time_t modified = 0;
    std::filesystem::perms permissions = std::filesystem::perms::none;
    bool is_directory = false;
    bool is_symlink = false;
    bool is_hidden = false;
    bool is_parent = false;
    bool is_executable = false;
    bool is_readable = true;
};

struct DiskSpaceInfo {
    std::uintmax_t capacity = 0;
    std::uintmax_t free = 0;
    std::uintmax_t available = 0;
    bool valid = false;
};

struct DirSizeStats {
    std::uintmax_t total_bytes = 0;
    std::size_t file_count = 0;
    std::size_t dir_count = 0;
    std::size_t error_count = 0;
    bool truncated = false;
};

struct OpResult {
    bool ok = false;
    std::string message;
    std::size_t items_processed = 0;

    static OpResult success(std::string msg, std::size_t count = 1) {
        return OpResult{true, std::move(msg), count};
    }

    static OpResult failure(std::string msg) {
        return OpResult{false, std::move(msg), 0};
    }
};

// Path & formatting helpers
std::string path_to_utf8(const std::filesystem::path& p);
std::filesystem::path utf8_to_path(std::string_view utf8);
std::string to_lower_ascii(std::string_view s);
bool is_hidden_name(std::string_view name);

std::string format_size(std::uintmax_t bytes);
std::string format_permissions(std::filesystem::perms p, bool is_dir, bool is_symlink);
std::string format_timestamp(std::time_t t);
std::string_view sort_field_label(SortField field) noexcept;
SortField next_sort_field(SortField field) noexcept;

// Directory listing, sorting & analytics
std::vector<FileEntry> list_directory(
    const std::filesystem::path& dir,
    const ListOptions& opts = {},
    std::string* error_out = nullptr);

void sort_entries(std::vector<FileEntry>& entries, const ListOptions& opts);
DiskSpaceInfo query_disk_space(const std::filesystem::path& dir);
DirSizeStats compute_directory_size(
    const std::filesystem::path& target,
    std::size_t max_entries = 250000);

// Safe filesystem operations with conflict checks & guardrails
OpResult safe_copy(
    const std::filesystem::path& src,
    const std::filesystem::path& dest_dir,
    bool overwrite = false);

OpResult safe_move_or_rename(
    const std::filesystem::path& src,
    const std::filesystem::path& dest,
    bool overwrite = false);

OpResult safe_mkdir(const std::filesystem::path& parent, std::string_view name);
OpResult safe_delete(const std::filesystem::path& target);

// Formatted directory tree renderer for CLI --tree
std::string render_tree(
    const std::filesystem::path& root,
    std::size_t max_depth = 3,
    std::size_t max_entries = 250,
    bool show_hidden = false);

} // namespace commander26
