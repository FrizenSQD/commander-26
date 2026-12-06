#include "commander26/bookmarks.hpp"
#include "commander26/model.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <ranges>
#include <sstream>

namespace commander26 {

namespace fs = std::filesystem;

namespace {

std::string sanitize_field(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        if (c == '\t' || c == '\r' || c == '\n') {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string trim_copy(std::string_view sv) {
    std::size_t start = 0;
    while (start < sv.size() && (sv[start] == ' ' || sv[start] == '\t' || sv[start] == '\r')) {
        ++start;
    }
    std::size_t end = sv.size();
    while (end > start && (sv[end - 1] == ' ' || sv[end - 1] == '\t' || sv[end - 1] == '\r')) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

} // namespace

BookmarkStore::BookmarkStore(fs::path storage_file)
    : storage_file_(std::move(storage_file)) {}

fs::path BookmarkStore::default_storage_path() {
    const char* home = nullptr;
#ifdef _WIN32
    home = std::getenv("USERPROFILE");
    if (!home || home[0] == '\0') {
        home = std::getenv("HOME");
    }
#else
    home = std::getenv("HOME");
#endif
    if (home && home[0] != '\0') {
        return utf8_to_path(home) / ".commander26-bookmarks";
    }
    return fs::path(".commander26-bookmarks");
}

bool BookmarkStore::load(std::string* error_out) {
    items_.clear();
    if (error_out) {
        error_out->clear();
    }

    std::error_code ec;
    if (!fs::exists(storage_file_, ec)) {
        return true; // Missing file is simply an empty bookmark list
    }

    std::ifstream in(storage_file_, std::ios::binary);
    if (!in) {
        if (error_out) {
            *error_out = "Failed to open bookmarks file: " + path_to_utf8(storage_file_);
        }
        return false;
    }

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::string trimmed = trim_copy(line);
        if (trimmed.empty() || trimmed.front() == '#') {
            continue;
        }
        const std::size_t tab = line.find('\t');
        if (tab == std::string::npos || tab == 0 || tab + 1 >= line.size()) {
            continue;
        }
        std::string name = trim_copy(std::string_view(line).substr(0, tab));
        std::string raw_path = trim_copy(std::string_view(line).substr(tab + 1));
        if (!name.empty() && !raw_path.empty()) {
            add_or_update(std::move(name), utf8_to_path(raw_path));
        }
    }
    return true;
}

bool BookmarkStore::save(std::string* error_out) const {
    if (error_out) {
        error_out->clear();
    }

    std::error_code ec;
    if (storage_file_.has_parent_path()) {
        fs::create_directories(storage_file_.parent_path(), ec);
    }

    std::ofstream out(storage_file_, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error_out) {
            *error_out = "Failed to write bookmarks file: " + path_to_utf8(storage_file_);
        }
        return false;
    }

    out << "# commander-26 quick-jump directory bookmarks (name<TAB>path)\n";
    for (const auto& bm : items_) {
        out << sanitize_field(bm.name) << '\t' << sanitize_field(path_to_utf8(bm.path)) << '\n';
    }
    out.flush();
    if (!out) {
        if (error_out) {
            *error_out = "Error flushing bookmarks file";
        }
        return false;
    }
    return true;
}

bool BookmarkStore::add_or_update(std::string name, fs::path path) {
    name = trim_copy(sanitize_field(name));
    if (name.empty() || path.empty()) {
        return false;
    }

    auto it = std::ranges::find_if(items_, [&name](const Bookmark& bm) { return bm.name == name; });
    if (it != items_.end()) {
        it->path = std::move(path);
    } else {
        items_.push_back(Bookmark{std::move(name), std::move(path)});
    }
    return true;
}

bool BookmarkStore::remove(std::string_view name) {
    const auto old_size = items_.size();
    std::erase_if(items_, [name](const Bookmark& bm) { return bm.name == name; });
    return items_.size() != old_size;
}

std::optional<Bookmark> BookmarkStore::find(std::string_view name) const {
    auto it = std::ranges::find_if(items_, [name](const Bookmark& bm) { return bm.name == name; });
    if (it == items_.end()) {
        return std::nullopt;
    }
    return *it;
}

} // namespace commander26
