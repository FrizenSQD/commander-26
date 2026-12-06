#include "commander26/fuzzy.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <ranges>
#include <system_error>

namespace commander26 {

namespace fs = std::filesystem;

namespace {

inline unsigned char lower_ascii_char(char c) noexcept {
    return static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(c)));
}

bool is_word_separator(char c) noexcept {
    return c == '/' || c == '\\' || c == '_' || c == '-' || c == '.' || c == ' ';
}

int position_bonus(std::string_view candidate, std::size_t pos) noexcept {
    int bonus = 0;
    if (pos == 0) {
        bonus += 24;
    } else {
        const char prev = candidate[pos - 1];
        const char curr = candidate[pos];
        if (is_word_separator(prev)) {
            bonus += 18;
            if (prev == '/' || prev == '\\') {
                bonus += 6; // Filename start after path separator
            }
        } else if (
            std::islower(static_cast<unsigned char>(prev)) &&
            std::isupper(static_cast<unsigned char>(curr))) {
            bonus += 15; // camelCase transition
        }
    }
    return bonus;
}

bool is_ignored_quick_jump_dir(std::string_view name) noexcept {
    return name == ".git" || name == "node_modules" || name == ".cache" || name == "__pycache__" ||
           name == ".vs" || name == ".idea";
}

} // namespace

FuzzyMatch fuzzy_match(std::string_view query, std::string_view candidate) {
    FuzzyMatch result;
    if (query.empty()) {
        result.matched = true;
        result.score = 0;
        return result;
    }
    if (candidate.empty() || query.size() > candidate.size()) {
        return result;
    }

    // Fast O(N) subsequence rejection pass
    {
        std::size_t qi = 0;
        for (std::size_t ci = 0; ci < candidate.size() && qi < query.size(); ++ci) {
            if (lower_ascii_char(query[qi]) == lower_ascii_char(candidate[ci])) {
                ++qi;
            }
        }
        if (qi != query.size()) {
            return result;
        }
    }

    const std::size_t qlen = query.size();
    const std::size_t clen = candidate.size();

    // Exact DP optimal alignment for responsive strings (<= 512 chars),
    // greedy boundary-aware fallback for exceptionally long paths.
    constexpr int kNegInf = std::numeric_limits<int>::min() / 4;
    constexpr std::size_t kDpLimit = 512;

    if (clen <= kDpLimit && qlen <= 128) {
        // dp_match[i][j] = best score matching query[0..i] ending exactly at candidate[j]
        // dp_best[i][j]  = best score matching query[0..i] ending at any index <= j
        std::vector<int> prev_match(clen, kNegInf);
        std::vector<int> prev_best(clen, kNegInf);
        std::vector<int> prev_best_idx(clen, -1);

        std::vector<int> curr_match(clen, kNegInf);
        std::vector<int> curr_best(clen, kNegInf);
        std::vector<int> curr_best_idx(clen, -1);

        // Parent pointers: parent[i * clen + j] = index in candidate matched for query[i - 1]
        std::vector<int> parent(qlen * clen, -1);
        std::vector<int> streak(qlen * clen, 0);

        for (std::size_t i = 0; i < qlen; ++i) {
            const unsigned char qc = lower_ascii_char(query[i]);
            std::fill(curr_match.begin(), curr_match.end(), kNegInf);

            for (std::size_t j = i; j < clen; ++j) {
                if (lower_ascii_char(candidate[j]) != qc) {
                    continue;
                }

                int base_score = 10 + position_bonus(candidate, j);
                if (query[i] == candidate[j]) {
                    base_score += 4; // Exact case match bonus
                }

                if (i == 0) {
                    // Penalize late start slightly so prefix matches win clearly
                    const int start_penalty = static_cast<int>(std::min<std::size_t>(j, 20));
                    curr_match[j] = base_score - start_penalty;
                    parent[i * clen + j] = -1;
                    streak[i * clen + j] = 1;
                } else {
                    int best_score = kNegInf;
                    int best_prev = -1;
                    int best_run = 1;

                    // Option A: consecutive match directly after j - 1
                    if (j > 0 && prev_match[j - 1] > kNegInf / 2) {
                        const int prev_run = streak[(i - 1) * clen + (j - 1)];
                        const int run_bonus = 16 + std::min(prev_run, 6) * 4;
                        const int score_consec = prev_match[j - 1] + base_score + run_bonus;
                        best_score = score_consec;
                        best_prev = static_cast<int>(j - 1);
                        best_run = prev_run + 1;
                    }

                    // Option B: non-consecutive jump from best previous match <= j - 1
                    if (j > 0 && prev_best[j - 1] > kNegInf / 2) {
                        const int p_idx = prev_best_idx[j - 1];
                        const int gap = static_cast<int>(j) - p_idx - 1;
                        const int gap_penalty = gap > 0 ? (2 + std::min(gap, 24)) : 0;
                        const int score_jump = prev_best[j - 1] + base_score - gap_penalty;
                        if (score_jump > best_score) {
                            best_score = score_jump;
                            best_prev = p_idx;
                            best_run = 1;
                        }
                    }

                    curr_match[j] = best_score;
                    parent[i * clen + j] = best_prev;
                    streak[i * clen + j] = best_run;
                }
            }

            // Build prefix maximums for next row
            int running_best = kNegInf;
            int running_idx = -1;
            for (std::size_t j = 0; j < clen; ++j) {
                if (curr_match[j] > running_best) {
                    running_best = curr_match[j];
                    running_idx = static_cast<int>(j);
                }
                curr_best[j] = running_best;
                curr_best_idx[j] = running_idx;
            }

            prev_match.swap(curr_match);
            prev_best.swap(curr_best);
            prev_best_idx.swap(curr_best_idx);
        }

        const int best_end = prev_best_idx[clen - 1];
        if (best_end < 0) {
            return result;
        }

        result.matched = true;
        result.positions.resize(qlen);
        int cur = best_end;
        for (std::size_t i = qlen; i-- > 0;) {
            result.positions[i] = static_cast<std::size_t>(cur);
            cur = parent[i * clen + static_cast<std::size_t>(cur)];
        }

        int final_score = prev_best[clen - 1];
        // Prefer tighter, shorter candidates
        final_score -= static_cast<int>(clen - qlen);

        // Exact full match or exact filename match bonus
        const std::size_t slash_pos = candidate.find_last_of("/\\");
        const std::string_view basename =
            slash_pos == std::string_view::npos ? candidate : candidate.substr(slash_pos + 1);
        if (to_lower_ascii(basename) == to_lower_ascii(query)) {
            final_score += 40;
        } else if (to_lower_ascii(basename).starts_with(to_lower_ascii(query))) {
            final_score += 18;
        }

        result.score = final_score;
        return result;
    }

    // Fallback linear greedy match for very long strings
    result.matched = true;
    result.positions.reserve(qlen);
    int score = 0;
    std::size_t prev_pos = 0;
    bool has_prev = false;
    std::size_t qi = 0;
    for (std::size_t ci = 0; ci < clen && qi < qlen; ++ci) {
        if (lower_ascii_char(query[qi]) == lower_ascii_char(candidate[ci])) {
            result.positions.push_back(ci);
            score += 10 + position_bonus(candidate, ci);
            if (has_prev && ci == prev_pos + 1) {
                score += 16;
            }
            prev_pos = ci;
            has_prev = true;
            ++qi;
        }
    }
    result.score = score - static_cast<int>(clen - qlen);
    return result;
}

std::vector<FuzzyRankedItem> filter_entries(
    const std::vector<FileEntry>& entries,
    std::string_view query) {
    std::vector<FuzzyRankedItem> ranked;
    ranked.reserve(entries.size());

    if (query.empty()) {
        for (std::size_t i = 0; i < entries.size(); ++i) {
            ranked.push_back(FuzzyRankedItem{
                i,
                entries[i].name,
                entries[i].full_path,
                entries[i].is_directory,
                FuzzyMatch{true, 0, {}},
            });
        }
        return ranked;
    }

    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].is_parent) {
            continue;
        }
        FuzzyMatch m = fuzzy_match(query, entries[i].name);
        if (m.matched) {
            ranked.push_back(FuzzyRankedItem{
                i,
                entries[i].name,
                entries[i].full_path,
                entries[i].is_directory,
                std::move(m),
            });
        }
    }

    std::ranges::stable_sort(ranked, [](const FuzzyRankedItem& a, const FuzzyRankedItem& b) {
        if (a.match.score != b.match.score) {
            return a.match.score > b.match.score;
        }
        if (a.label.size() != b.label.size()) {
            return a.label.size() < b.label.size();
        }
        return to_lower_ascii(a.label) < to_lower_ascii(b.label);
    });

    return ranked;
}

std::vector<FuzzyRankedItem> quick_jump_search(
    const fs::path& root,
    std::string_view query,
    std::size_t max_depth,
    std::size_t max_scanned,
    std::size_t max_results,
    bool show_hidden) {
    std::vector<FuzzyRankedItem> results;
    std::error_code ec;
    if (!fs::exists(root, ec) || !fs::is_directory(root, ec)) {
        return results;
    }

    const fs::path base = fs::weakly_canonical(root, ec);
    const fs::path effective_root = ec ? root : base;

    fs::recursive_directory_iterator it(
        effective_root, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        return results;
    }

    std::size_t scanned = 0;
    for (const fs::recursive_directory_iterator end; it != end;) {
        if (scanned >= max_scanned) {
            break;
        }

        const int depth = it.depth();
        const std::string fname = path_to_utf8(it->path().filename());
        std::error_code st_ec;
        const bool is_dir = it->is_directory(st_ec) && !st_ec;

        const bool hidden = is_hidden_name(fname);
        if ((!show_hidden && (hidden || (is_dir && is_ignored_quick_jump_dir(fname)))) ||
            static_cast<std::size_t>(depth) >= max_depth) {
            if (is_dir) {
                it.disable_recursion_pending();
            }
            if (!show_hidden && (hidden || (is_dir && is_ignored_quick_jump_dir(fname)))) {
                std::error_code inc_ec;
                it.increment(inc_ec);
                if (inc_ec) {
                    break;
                }
                continue;
            }
        }

        ++scanned;
        std::error_code rel_ec;
        const fs::path rel = fs::relative(it->path(), effective_root, rel_ec);
        std::string label = path_to_utf8(rel_ec ? it->path().filename() : rel);
        std::ranges::replace(label, '\\', '/');
        if (is_dir && !label.ends_with('/')) {
            label.push_back('/');
        }

        FuzzyMatch m = fuzzy_match(query, label);
        if (m.matched) {
            results.push_back(FuzzyRankedItem{
                scanned,
                std::move(label),
                it->path(),
                is_dir,
                std::move(m),
            });
        }

        std::error_code inc_ec;
        it.increment(inc_ec);
        if (inc_ec) {
            break;
        }
    }

    std::ranges::stable_sort(results, [](const FuzzyRankedItem& a, const FuzzyRankedItem& b) {
        if (a.match.score != b.match.score) {
            return a.match.score > b.match.score;
        }
        if (a.label.size() != b.label.size()) {
            return a.label.size() < b.label.size();
        }
        return to_lower_ascii(a.label) < to_lower_ascii(b.label);
    });

    if (results.size() > max_results) {
        results.resize(max_results);
    }
    return results;
}

} // namespace commander26
