#include "commander26/viewer.hpp"
#include "commander26/model.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <fstream>
#include <unordered_set>

namespace commander26 {

namespace fs = std::filesystem;

namespace {

std::size_t utf8_char_len(unsigned char lead) noexcept {
    if ((lead & 0x80u) == 0) {
        return 1;
    }
    if ((lead & 0xE0u) == 0xC0u) {
        return 2;
    }
    if ((lead & 0xF0u) == 0xE0u) {
        return 3;
    }
    if ((lead & 0xF8u) == 0xF0u) {
        return 4;
    }
    return 1; // Invalid continuation byte fallback
}

bool is_ident_start(char c) noexcept {
    const unsigned char u = static_cast<unsigned char>(c);
    return std::isalpha(u) != 0 || c == '_';
}

bool is_ident_char(char c) noexcept {
    const unsigned char u = static_cast<unsigned char>(c);
    return std::isalnum(u) != 0 || c == '_';
}

const std::unordered_set<std::string_view>& keywords_for(std::string_view lang) {
    static const std::unordered_set<std::string_view> kCppKeywords = {
        "alignas",   "alignof",  "auto",      "bool",      "break",    "case",      "catch",
        "class",     "const",    "consteval", "constexpr", "constinit","continue",  "co_await",
        "co_return", "co_yield", "decltype",  "default",   "delete",   "do",        "else",
        "enum",      "explicit", "export",    "extern",    "false",    "for",       "friend",
        "goto",      "if",       "import",    "inline",    "module",   "mutable",   "namespace",
        "new",       "noexcept", "nullptr",   "operator",  "override", "private",   "protected",
        "public",    "return",   "sizeof",    "static",    "struct",   "switch",    "template",
        "this",      "throw",    "true",      "try",       "typedef",  "typename",  "union",
        "using",     "virtual",  "volatile",  "while",     "final",    "requires",  "concept",
    };
    static const std::unordered_set<std::string_view> kPythonKeywords = {
        "and",   "as",     "assert", "async", "await",  "break",  "class",  "continue",
        "def",   "del",    "elif",   "else",  "except", "False",  "finally","for",
        "from",  "global", "if",     "import","in",     "is",     "lambda", "None",
        "nonlocal","not",  "or",     "pass",  "raise",  "return", "True",   "try",
        "while", "with",   "yield",  "match", "case",
    };
    static const std::unordered_set<std::string_view> kJsKeywords = {
        "async",   "await",   "break",  "case",     "catch",   "class",  "const",  "continue",
        "default", "delete",  "do",     "else",     "enum",    "export", "extends","false",
        "finally", "for",     "from",   "function", "if",      "import", "in",     "interface",
        "let",     "new",     "null",   "of",       "return",  "static", "super",  "switch",
        "this",    "throw",   "true",   "try",      "type",    "typeof", "undefined","var",
        "while",   "yield",
    };
    static const std::unordered_set<std::string_view> kRustGoKeywords = {
        "as",      "async", "await",  "break",  "chan",   "const",  "continue","crate",
        "defer",   "else",  "enum",   "extern", "false",  "fn",     "for",     "func",
        "go",      "if",    "impl",   "import", "in",     "interface","let",   "loop",
        "map",     "match", "mod",    "mut",    "nil",    "package","pub",     "range",
        "ref",     "return","select", "self",   "Self",   "static", "struct",  "trait",
        "true",    "type",  "unsafe", "use",    "var",    "where",  "while",
    };
    static const std::unordered_set<std::string_view> kShellKeywords = {
        "if", "then", "else", "elif", "fi", "for", "in", "do", "done", "while", "case",
        "esac", "function", "return", "local", "export", "exit", "true", "false",
    };
    static const std::unordered_set<std::string_view> kEmpty;

    if (lang == "C/C++") {
        return kCppKeywords;
    }
    if (lang == "Python") {
        return kPythonKeywords;
    }
    if (lang == "JavaScript/TS") {
        return kJsKeywords;
    }
    if (lang == "Rust" || lang == "Go") {
        return kRustGoKeywords;
    }
    if (lang == "Shell") {
        return kShellKeywords;
    }
    return kEmpty;
}

const std::unordered_set<std::string_view>& types_for(std::string_view lang) {
    static const std::unordered_set<std::string_view> kCppTypes = {
        "void",     "char",      "char8_t",   "char16_t",  "char32_t", "wchar_t",
        "short",    "int",       "long",      "float",     "double",   "signed",
        "unsigned", "size_t",    "int8_t",    "int16_t",   "int32_t",  "int64_t",
        "uint8_t",  "uint16_t",  "uint32_t",  "uint64_t",  "uintmax_t","string",
        "string_view","vector",  "array",     "span",      "optional", "expected",
        "unordered_map","unordered_set","path","std",
    };
    static const std::unordered_set<std::string_view> kCommonTypes = {
        "str",    "int",    "float",  "bool",   "list",   "dict",   "set",   "tuple",
        "string", "number", "boolean","void",   "any",    "unknown","never", "Promise",
        "u8",     "u16",    "u32",    "u64",    "usize",  "i8",     "i16",   "i32",
        "i64",    "isize",  "f32",    "f64",    "String", "Vec",    "Option","Result",
        "error",  "byte",   "rune",
    };
    static const std::unordered_set<std::string_view> kEmpty;

    if (lang == "C/C++") {
        return kCppTypes;
    }
    if (lang == "Python" || lang == "JavaScript/TS" || lang == "Rust" || lang == "Go") {
        return kCommonTypes;
    }
    return kEmpty;
}

void push_segment(std::vector<StyledSegment>& out, SyntaxKind kind, std::string_view text) {
    if (text.empty()) {
        return;
    }
    if (!out.empty() && out.back().kind == kind) {
        out.back().text.append(text);
    } else {
        out.push_back(StyledSegment{std::string(text), kind});
    }
}

std::string expand_tabs_and_sanitize(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size();) {
        const unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c == '\t') {
            out.append("    ");
            ++i;
        } else if (c == '\r') {
            ++i;
        } else if (c < 0x20 || c == 0x7F) {
            out.push_back('.');
            ++i;
        } else {
            const std::size_t len = std::min(utf8_char_len(c), raw.size() - i);
            out.append(raw.substr(i, len));
            i += len;
        }
    }
    return out;
}

} // namespace

std::size_t utf8_codepoint_count(std::string_view text) noexcept {
    std::size_t count = 0;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t len = utf8_char_len(static_cast<unsigned char>(text[i]));
        i += std::min(len, text.size() - i);
        ++count;
    }
    return count;
}

std::string utf8_truncate(std::string_view text, std::size_t max_cols) {
    if (max_cols == 0) {
        return {};
    }
    std::string out;
    out.reserve(std::min(text.size(), max_cols * 4));
    std::size_t cols = 0;
    for (std::size_t i = 0; i < text.size() && cols < max_cols;) {
        const std::size_t len = std::min(
            utf8_char_len(static_cast<unsigned char>(text[i])), text.size() - i);
        out.append(text.substr(i, len));
        i += len;
        ++cols;
    }
    return out;
}

std::vector<std::string> utf8_split_glyphs(std::string_view text) {
    std::vector<std::string> glyphs;
    glyphs.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t len = std::min(
            utf8_char_len(static_cast<unsigned char>(text[i])), text.size() - i);
        glyphs.emplace_back(text.substr(i, len));
        i += len;
    }
    return glyphs;
}

std::string detect_language(const fs::path& path) {
    const std::string fname = to_lower_ascii(path_to_utf8(path.filename()));
    if (fname == "makefile" || fname == "gnumakefile") {
        return "Shell";
    }
    std::string ext = path_to_utf8(path.extension());
    if (!ext.empty() && ext.front() == '.') {
        ext = to_lower_ascii(std::string_view(ext).substr(1));
    }

    if (ext == "cpp" || ext == "cc" || ext == "cxx" || ext == "c" || ext == "h" ||
        ext == "hpp" || ext == "hxx" || ext == "inl") {
        return "C/C++";
    }
    if (ext == "py" || ext == "pyi") {
        return "Python";
    }
    if (ext == "js" || ext == "jsx" || ext == "ts" || ext == "tsx" || ext == "mjs" ||
        ext == "cjs") {
        return "JavaScript/TS";
    }
    if (ext == "rs") {
        return "Rust";
    }
    if (ext == "go") {
        return "Go";
    }
    if (ext == "json" || ext == "jsonc") {
        return "JSON";
    }
    if (ext == "md" || ext == "markdown") {
        return "Markdown";
    }
    if (ext == "sh" || ext == "bash" || ext == "zsh" || ext == "ps1" || ext == "bat" ||
        ext == "cmd") {
        return "Shell";
    }
    if (ext == "yml" || ext == "yaml" || ext == "toml" || ext == "ini" || ext == "cfg") {
        return "Config";
    }
    return "Plain Text";
}

bool detect_binary_bytes(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.empty()) {
        return false;
    }
    const std::size_t probe = std::min<std::size_t>(bytes.size(), 4096);
    std::size_t suspicious = 0;
    for (std::size_t i = 0; i < probe; ++i) {
        const std::uint8_t b = bytes[i];
        if (b == 0x00) {
            return true;
        }
        if (b < 0x20 && b != '\t' && b != '\n' && b != '\r' && b != '\f' && b != '\v') {
            ++suspicious;
        }
    }
    return (suspicious * 100) > (probe * 30);
}

FileInspection load_file_for_inspection(const fs::path& path, std::size_t max_bytes) {
    FileInspection doc;
    doc.path = path;
    doc.language_hint = detect_language(path);

    std::error_code ec;
    if (!fs::exists(path, ec)) {
        doc.error = "File does not exist: " + path_to_utf8(path);
        return doc;
    }
    if (fs::is_directory(path, ec)) {
        doc.error = "Cannot inspect a directory directly";
        return doc;
    }

    const auto fsize = fs::file_size(path, ec);
    if (!ec) {
        doc.file_size = fsize;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        doc.error = "Unable to open file for reading: " + path_to_utf8(path);
        return doc;
    }

    const std::size_t to_read =
        doc.file_size > 0
            ? static_cast<std::size_t>(std::min<std::uintmax_t>(doc.file_size, max_bytes))
            : max_bytes;
    doc.raw_bytes.resize(to_read);
    if (to_read > 0) {
        in.read(reinterpret_cast<char*>(doc.raw_bytes.data()), static_cast<std::streamsize>(to_read));
        const std::streamsize got = in.gcount();
        doc.raw_bytes.resize(static_cast<std::size_t>(std::max<std::streamsize>(0, got)));
    }
    doc.truncated = doc.file_size > doc.raw_bytes.size();
    doc.is_binary = detect_binary_bytes(doc.raw_bytes);
    if (doc.is_binary) {
        doc.language_hint = "Binary";
    }

    // Split text lines cleanly even for UTF-8 files
    std::string_view view(
        reinterpret_cast<const char*>(doc.raw_bytes.data()), doc.raw_bytes.size());
    std::size_t start = 0;
    while (start <= view.size()) {
        const std::size_t nl = view.find('\n', start);
        if (nl == std::string_view::npos) {
            if (start < view.size() || doc.lines.empty()) {
                doc.lines.push_back(expand_tabs_and_sanitize(view.substr(start)));
            }
            break;
        }
        doc.lines.push_back(expand_tabs_and_sanitize(view.substr(start, nl - start)));
        start = nl + 1;
        if (start == view.size()) {
            break;
        }
    }

    return doc;
}

std::vector<StyledSegment> tokenize_line(std::string_view line, std::string_view language_hint) {
    std::vector<StyledSegment> out;
    if (line.empty()) {
        return out;
    }

    if (language_hint == "Markdown") {
        std::size_t first = line.find_first_not_of(" \t");
        if (first != std::string_view::npos && line[first] == '#') {
            push_segment(out, SyntaxKind::Keyword, line);
            return out;
        }
        if (first != std::string_view::npos && line.substr(first).starts_with("```")) {
            push_segment(out, SyntaxKind::Preprocessor, line);
            return out;
        }
        if (first != std::string_view::npos && line[first] == '>') {
            push_segment(out, SyntaxKind::Comment, line);
            return out;
        }
    }

    const bool c_style =
        language_hint == "C/C++" || language_hint == "JavaScript/TS" ||
        language_hint == "Rust" || language_hint == "Go";
    const bool hash_comment =
        language_hint == "Python" || language_hint == "Shell" || language_hint == "Config";
    const bool cpp_preproc = language_hint == "C/C++";

    if (cpp_preproc) {
        const std::size_t first = line.find_first_not_of(" \t");
        if (first != std::string_view::npos && line[first] == '#') {
            push_segment(out, SyntaxKind::Preprocessor, line);
            return out;
        }
    }

    const auto& keywords = keywords_for(language_hint);
    const auto& types = types_for(language_hint);

    std::size_t i = 0;
    while (i < line.size()) {
        const char c = line[i];

        // Single-line comments
        if (c_style && c == '/' && i + 1 < line.size() && line[i + 1] == '/') {
            push_segment(out, SyntaxKind::Comment, line.substr(i));
            break;
        }
        if (c_style && c == '/' && i + 1 < line.size() && line[i + 1] == '*') {
            const std::size_t end = line.find("*/", i + 2);
            if (end == std::string_view::npos) {
                push_segment(out, SyntaxKind::Comment, line.substr(i));
                break;
            }
            push_segment(out, SyntaxKind::Comment, line.substr(i, end + 2 - i));
            i = end + 2;
            continue;
        }
        if (hash_comment && c == '#') {
            push_segment(out, SyntaxKind::Comment, line.substr(i));
            break;
        }

        // String or char literal
        if (c == '"' || c == '\'' || (language_hint == "JavaScript/TS" && c == '`')) {
            const char quote = c;
            std::size_t j = i + 1;
            while (j < line.size()) {
                if (line[j] == '\\' && j + 1 < line.size()) {
                    j += 2;
                    continue;
                }
                if (line[j] == quote) {
                    ++j;
                    break;
                }
                ++j;
            }
            // In JSON, keys before ':' get Type color for crisp readability
            SyntaxKind kind = SyntaxKind::String;
            if (language_hint == "JSON") {
                std::size_t look = j;
                while (look < line.size() && (line[look] == ' ' || line[look] == '\t')) {
                    ++look;
                }
                if (look < line.size() && line[look] == ':') {
                    kind = SyntaxKind::Type;
                }
            }
            push_segment(out, kind, line.substr(i, j - i));
            i = j;
            continue;
        }

        // Numeric literal
        if (std::isdigit(static_cast<unsigned char>(c))) {
            std::size_t j = i + 1;
            while (j < line.size() &&
                   (std::isalnum(static_cast<unsigned char>(line[j])) || line[j] == '.' ||
                    line[j] == '_' || line[j] == '\'')) {
                ++j;
            }
            push_segment(out, SyntaxKind::Number, line.substr(i, j - i));
            i = j;
            continue;
        }

        // Identifier / keyword / type
        if (is_ident_start(c)) {
            std::size_t j = i + 1;
            while (j < line.size() && is_ident_char(line[j])) {
                ++j;
            }
            const std::string_view word = line.substr(i, j - i);
            SyntaxKind kind = SyntaxKind::Plain;
            if (keywords.contains(word)) {
                kind = SyntaxKind::Keyword;
            } else if (types.contains(word)) {
                kind = SyntaxKind::Type;
            } else if (
                language_hint == "JSON" &&
                (word == "true" || word == "false" || word == "null")) {
                kind = SyntaxKind::Keyword;
            }
            push_segment(out, kind, word);
            i = j;
            continue;
        }

        // UTF-8 safe single character advance
        const std::size_t len = std::min(
            utf8_char_len(static_cast<unsigned char>(c)), line.size() - i);
        push_segment(out, SyntaxKind::Plain, line.substr(i, len));
        i += len;
    }

    return out;
}

std::vector<TextLineView> slice_text_lines(
    const FileInspection& doc,
    std::size_t start_line,
    std::size_t count) {
    std::vector<TextLineView> out;
    if (start_line >= doc.lines.size() || count == 0) {
        return out;
    }
    const std::size_t end = std::min(doc.lines.size(), start_line + count);
    out.reserve(end - start_line);
    for (std::size_t i = start_line; i < end; ++i) {
        TextLineView row;
        row.line_number = i + 1;
        row.raw_text = doc.lines[i];
        row.segments = tokenize_line(row.raw_text, doc.language_hint);
        out.push_back(std::move(row));
    }
    return out;
}

std::string format_hex_row(std::uint64_t offset, std::span<const std::uint8_t> chunk) {
    constexpr std::size_t kCols = 16;
    const std::size_t n = std::min(chunk.size(), kCols);

    std::string out;
    out.reserve(80);
    out.append(std::format("{:08X} | ", offset));

    for (std::size_t i = 0; i < kCols; ++i) {
        if (i == 8) {
            out.push_back(' ');
        }
        if (i < n) {
            out.append(std::format("{:02X}", chunk[i]));
        } else {
            out.append("  ");
        }
        if (i + 1 < kCols) {
            out.push_back(' ');
        }
    }

    out.append(" | ");
    for (std::size_t i = 0; i < n; ++i) {
        const std::uint8_t b = chunk[i];
        out.push_back((b >= 0x20 && b <= 0x7E) ? static_cast<char>(b) : '.');
    }
    return out;
}

std::size_t hex_row_count(std::size_t byte_count) noexcept {
    if (byte_count == 0) {
        return 0;
    }
    return (byte_count + 15) / 16;
}

std::vector<HexRow> slice_hex_rows(
    std::span<const std::uint8_t> bytes,
    std::size_t start_row,
    std::size_t count) {
    std::vector<HexRow> rows;
    const std::size_t total = hex_row_count(bytes.size());
    if (start_row >= total || count == 0) {
        return rows;
    }
    const std::size_t end_row = std::min(total, start_row + count);
    rows.reserve(end_row - start_row);
    for (std::size_t r = start_row; r < end_row; ++r) {
        const std::size_t byte_offset = r * 16;
        const std::size_t len = std::min<std::size_t>(16, bytes.size() - byte_offset);
        const auto chunk = bytes.subspan(byte_offset, len);
        HexRow hr;
        hr.offset = static_cast<std::uint64_t>(byte_offset);
        hr.bytes.assign(chunk.begin(), chunk.end());
        hr.formatted = format_hex_row(hr.offset, chunk);
        rows.push_back(std::move(hr));
    }
    return rows;
}

} // namespace commander26
