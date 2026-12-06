#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace commander26 {

enum class GitBadge : char {
    None = ' ',
    Modified = 'M',
    Added = 'A',
    Deleted = 'D',
    Renamed = 'R',
    Untracked = '?',
    Conflict = '!',
};

struct GitRepoState {
    bool in_repo = false;
    std::filesystem::path repo_root;
    std::string branch;
    bool dirty = false;
    std::size_t modified_count = 0;
    std::size_t untracked_count = 0;
    std::unordered_map<std::string, GitBadge> file_badges;
};

// Pure helpers (unit-testable without spawning git)
std::string parse_git_head_content(std::string_view head_content);
std::optional<std::pair<std::string, GitBadge>> parse_git_porcelain_line(std::string_view line);

// Inspects the Git repository containing `dir`.
// Always parses `.git/HEAD` directly; optionally runs `git status --porcelain` with graceful fallback.
GitRepoState inspect_git_repo(const std::filesystem::path& dir, bool query_porcelain = true);

// Looks up the status badge for a specific file or directory inside `state.repo_root`.
GitBadge lookup_git_badge(const GitRepoState& state, const std::filesystem::path& entry_path);

} // namespace commander26
