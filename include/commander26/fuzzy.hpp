#pragma once

#include "commander26/model.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace commander26 {

struct FuzzyMatch {
    bool matched = false;
    int score = 0;
    std::vector<std::size_t> positions;
};

struct FuzzyRankedItem {
    std::size_t entry_index = 0;
    std::string label;
    std::filesystem::path path;
    bool is_directory = false;
    FuzzyMatch match;
};

// Subsequence fuzzy matcher with boundary, camelCase, prefix, and consecutive bonuses.
FuzzyMatch fuzzy_match(std::string_view query, std::string_view candidate);

// Filters and ranks directory entries for instant '/' live pane filtering.
std::vector<FuzzyRankedItem> filter_entries(
    const std::vector<FileEntry>& entries,
    std::string_view query);

// Global Quick-Jump fuzzy search across subdirectories of `root`.
std::vector<FuzzyRankedItem> quick_jump_search(
    const std::filesystem::path& root,
    std::string_view query,
    std::size_t max_depth = 5,
    std::size_t max_scanned = 4000,
    std::size_t max_results = 50,
    bool show_hidden = false);

} // namespace commander26
