#include "commander26/git_status.hpp"
#include "commander26/model.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace commander26 {

namespace fs = std::filesystem;

namespace {

int badge_priority(GitBadge b) noexcept {
    switch (b) {
        case GitBadge::None:
            return 0;
        case GitBadge::Untracked:
            return 1;
        case GitBadge::Added:
            return 2;
        case GitBadge::Renamed:
            return 3;
        case GitBadge::Deleted:
            return 4;
        case GitBadge::Modified:
            return 5;
        case GitBadge::Conflict:
            return 6;
    }
    return 0;
}

std::string normalize_rel_path(std::string s) {
    std::ranges::replace(s, '\\', '/');
    while (s.size() > 1 && s.back() == '/') {
        s.pop_back();
    }
    if (s.starts_with("./")) {
        s.erase(0, 2);
    }
    return s;
}

std::string trim_ws(std::string_view sv) {
    std::size_t b = 0;
    while (b < sv.size() && (sv[b] == ' ' || sv[b] == '\t' || sv[b] == '\r' || sv[b] == '\n')) {
        ++b;
    }
    std::size_t e = sv.size();
    while (e > b &&
           (sv[e - 1] == ' ' || sv[e - 1] == '\t' || sv[e - 1] == '\r' || sv[e - 1] == '\n')) {
        --e;
    }
    return std::string(sv.substr(b, e - b));
}

bool resolve_git_dir(const fs::path& dir, fs::path& repo_root_out, fs::path& git_dir_out) {
    std::error_code ec;
    fs::path cur = fs::weakly_canonical(dir, ec);
    if (ec) {
        cur = dir;
    }
    if (!fs::is_directory(cur, ec)) {
        cur = cur.parent_path();
    }

    for (int depth = 0; depth < 64 && !cur.empty(); ++depth) {
        const fs::path dot_git = cur / ".git";
        if (fs::exists(dot_git, ec)) {
            if (fs::is_directory(dot_git, ec)) {
                repo_root_out = cur;
                git_dir_out = dot_git;
                return true;
            }
            if (fs::is_regular_file(dot_git, ec)) {
                std::ifstream in(dot_git);
                std::string line;
                if (std::getline(in, line)) {
                    const std::string trimmed = trim_ws(line);
                    constexpr std::string_view kPrefix = "gitdir:";
                    if (trimmed.starts_with(kPrefix)) {
                        const std::string rel = trim_ws(std::string_view(trimmed).substr(kPrefix.size()));
                        fs::path target = utf8_to_path(rel);
                        if (target.is_relative()) {
                            target = cur / target;
                        }
                        repo_root_out = cur;
                        git_dir_out = target;
                        return true;
                    }
                }
            }
        }
        const fs::path parent = cur.parent_path();
        if (parent == cur) {
            break;
        }
        cur = parent;
    }
    return false;
}

std::string shell_quote(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 4);
#ifdef _WIN32
    out.push_back('"');
    for (char c : s) {
        if (c == '"') {
            out.append("\\\"");
        } else {
            out.push_back(c);
        }
    }
    out.push_back('"');
#else
    out.push_back('\'');
    for (char c : s) {
        if (c == '\'') {
            out.append("'\\''");
        } else {
            out.push_back(c);
        }
    }
    out.push_back('\'');
#endif
    return out;
}

void merge_badge(std::unordered_map<std::string, GitBadge>& map, const std::string& key, GitBadge b) {
    auto it = map.find(key);
    if (it == map.end() || badge_priority(b) > badge_priority(it->second)) {
        map[key] = b;
    }
}

void probe_git_porcelain(GitRepoState& state) {
    const std::string root_str = path_to_utf8(state.repo_root);
#ifdef _WIN32
    const std::string cmd =
        "git -C " + shell_quote(root_str) +
        " status --porcelain=v1 --untracked-files=normal 2>NUL";
    FILE* pipe = _popen(cmd.c_str(), "r");
#else
    const std::string cmd =
        "git -C " + shell_quote(root_str) +
        " status --porcelain=v1 --untracked-files=normal 2>/dev/null";
    FILE* pipe = popen(cmd.c_str(), "r");
#endif
    if (!pipe) {
        return;
    }

    std::string output;
    std::array<char, 1024> buf{};
    while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
        output.append(buf.data());
        if (output.size() > 512 * 1024) {
            break;
        }
    }

#ifdef _WIN32
    const int rc = _pclose(pipe);
#else
    const int rc = pclose(pipe);
#endif
    if (rc != 0) {
        return;
    }

    std::istringstream iss(output);
    std::string line;
    while (std::getline(iss, line)) {
        auto parsed = parse_git_porcelain_line(line);
        if (!parsed) {
            continue;
        }
        const std::string norm = normalize_rel_path(parsed->first);
        const GitBadge badge = parsed->second;
        if (norm.empty() || badge == GitBadge::None) {
            continue;
        }

        state.dirty = true;
        if (badge == GitBadge::Untracked) {
            ++state.untracked_count;
        } else {
            ++state.modified_count;
        }

        merge_badge(state.file_badges, norm, badge);

        // Propagate badge upward to parent folders inside the repository
        std::size_t slash = norm.find_last_of('/');
        while (slash != std::string::npos) {
            const std::string parent_key = norm.substr(0, slash);
            merge_badge(state.file_badges, parent_key, badge);
            slash = parent_key.find_last_of('/');
        }
    }
}

} // namespace

std::string parse_git_head_content(std::string_view head_content) {
    const std::string trimmed = trim_ws(head_content);
    if (trimmed.empty()) {
        return "HEAD";
    }
    constexpr std::string_view kRefHeads = "ref: refs/heads/";
    if (trimmed.starts_with(kRefHeads)) {
        return trimmed.substr(kRefHeads.size());
    }
    constexpr std::string_view kRef = "ref: ";
    if (trimmed.starts_with(kRef)) {
        const std::string_view rest = std::string_view(trimmed).substr(kRef.size());
        const std::size_t slash = rest.find_last_of('/');
        return std::string(slash == std::string_view::npos ? rest : rest.substr(slash + 1));
    }
    // Detached HEAD commit hash
    const std::size_t short_len = std::min<std::size_t>(7, trimmed.size());
    return "@" + trimmed.substr(0, short_len);
}

std::optional<std::pair<std::string, GitBadge>> parse_git_porcelain_line(std::string_view line) {
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    if (line.size() < 4 || line[2] != ' ') {
        return std::nullopt;
    }

    const char x = line[0];
    const char y = line[1];
    std::string_view raw_path = line.substr(3);

    // Handle rename syntax: "old -> new"
    const std::size_t arrow = raw_path.find(" -> ");
    if (arrow != std::string_view::npos) {
        raw_path = raw_path.substr(arrow + 4);
    }

    // Strip optional quotes emitted by git for special filenames
    if (raw_path.size() >= 2 && raw_path.front() == '"' && raw_path.back() == '"') {
        raw_path = raw_path.substr(1, raw_path.size() - 2);
    }

    GitBadge badge = GitBadge::None;
    if (x == 'U' || y == 'U' || (x == 'A' && y == 'A') || (x == 'D' && y == 'D')) {
        badge = GitBadge::Conflict;
    } else if (x == '?' && y == '?') {
        badge = GitBadge::Untracked;
    } else if (x == 'M' || y == 'M') {
        badge = GitBadge::Modified;
    } else if (x == 'A' || y == 'A') {
        badge = GitBadge::Added;
    } else if (x == 'R' || y == 'R' || x == 'C' || y == 'C') {
        badge = GitBadge::Renamed;
    } else if (x == 'D' || y == 'D') {
        badge = GitBadge::Deleted;
    }

    if (badge == GitBadge::None) {
        return std::nullopt;
    }
    return std::make_pair(normalize_rel_path(std::string(raw_path)), badge);
}

GitRepoState inspect_git_repo(const fs::path& dir, bool query_porcelain) {
    GitRepoState state;
    fs::path git_dir;
    if (!resolve_git_dir(dir, state.repo_root, git_dir)) {
        return state;
    }

    state.in_repo = true;
    const fs::path head_file = git_dir / "HEAD";
    std::ifstream in(head_file);
    if (in) {
        std::string head_line;
        std::getline(in, head_line);
        state.branch = parse_git_head_content(head_line);
    } else {
        state.branch = "HEAD";
    }

    if (query_porcelain) {
        probe_git_porcelain(state);
    }
    return state;
}

GitBadge lookup_git_badge(const GitRepoState& state, const fs::path& entry_path) {
    if (!state.in_repo || state.file_badges.empty()) {
        return GitBadge::None;
    }
    std::error_code ec;
    const fs::path rel = fs::relative(entry_path, state.repo_root, ec);
    if (ec) {
        return GitBadge::None;
    }
    const std::string key = normalize_rel_path(path_to_utf8(rel));
    auto it = state.file_badges.find(key);
    return it == state.file_badges.end() ? GitBadge::None : it->second;
}

} // namespace commander26
