#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace commander26 {

enum class SyntaxKind {
    Plain,
    Keyword,
    Type,
    String,
    Comment,
    Number,
    Preprocessor,
};

struct StyledSegment {
    std::string text;
    SyntaxKind kind = SyntaxKind::Plain;
};

struct TextLineView {
    std::size_t line_number = 0; // 1-based
    std::string raw_text;
    std::vector<StyledSegment> segments;
};

struct HexRow {
    std::uint64_t offset = 0;
    std::vector<std::uint8_t> bytes;
    std::string formatted;
};

struct FileInspection {
    std::filesystem::path path;
    std::uintmax_t file_size = 0;
    bool is_binary = false;
    bool truncated = false;
    std::string language_hint;
    std::vector<std::string> lines;
    std::vector<std::uint8_t> raw_bytes;
    std::string error;

    bool ok() const noexcept { return error.empty(); }
};

// UTF-8 safe helpers (codepoint-aware truncation & width)
std::size_t utf8_codepoint_count(std::string_view text) noexcept;
std::string utf8_truncate(std::string_view text, std::size_t max_cols);
std::vector<std::string> utf8_split_glyphs(std::string_view text);

// File inspection engine
std::string detect_language(const std::filesystem::path& path);
bool detect_binary_bytes(std::span<const std::uint8_t> bytes) noexcept;

FileInspection load_file_for_inspection(
    const std::filesystem::path& path,
    std::size_t max_bytes = 1024 * 1024);

std::vector<StyledSegment> tokenize_line(
    std::string_view line,
    std::string_view language_hint);

std::vector<TextLineView> slice_text_lines(
    const FileInspection& doc,
    std::size_t start_line,
    std::size_t count);

// Classic 16-byte Hex-Dump formatter: OFFSET | 16 HEX BYTES | ASCII
std::string format_hex_row(std::uint64_t offset, std::span<const std::uint8_t> chunk);
std::size_t hex_row_count(std::size_t byte_count) noexcept;
std::vector<HexRow> slice_hex_rows(
    std::span<const std::uint8_t> bytes,
    std::size_t start_row,
    std::size_t count);

} // namespace commander26
