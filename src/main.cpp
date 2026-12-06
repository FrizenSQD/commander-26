#include "commander26/model.hpp"
#include "commander26/theme.hpp"
#include "commander26/ui.hpp"

#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

std::size_t parse_size_arg(std::string_view sv, std::size_t fallback) noexcept {
    std::size_t val = 0;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val);
    if (ec == std::errc{} && ptr == sv.data() + sv.size()) {
        return val;
    }
    return fallback;
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    using namespace commander26;
    namespace fs = std::filesystem;

    std::vector<std::string_view> args;
    args.reserve(static_cast<std::size_t>(argc > 1 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }

    ThemeId theme = ThemeId::ClassicNC;
    std::vector<std::string_view> positional;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];

        if (arg == "--version" || arg == "-v") {
            print_cli_version(std::cout);
            return 0;
        }
        if (arg == "--help" || arg == "-h") {
            print_cli_help(std::cout);
            return 0;
        }
        if (arg == "--theme") {
            if (i + 1 >= args.size()) {
                std::cerr << "error: --theme requires a value (classic-nc, obsidian-26, amber-crt)\n";
                return 2;
            }
            const auto parsed = parse_theme_id(args[++i]);
            if (!parsed) {
                std::cerr << "error: unknown theme '" << args[i] << "'\n";
                return 2;
            }
            theme = *parsed;
            continue;
        }
        if (arg == "--inspect") {
            if (i + 1 >= args.size()) {
                std::cerr << "error: --inspect requires a file path\n";
                return 2;
            }
            const fs::path target = utf8_to_path(args[++i]);
            bool hex_mode = false;
            std::size_t max_lines = 40;
            std::size_t offset = 0;
            for (std::size_t j = i + 1; j < args.size(); ++j) {
                if (args[j] == "--hex") {
                    hex_mode = true;
                } else if (args[j] == "--lines" && j + 1 < args.size()) {
                    max_lines = parse_size_arg(args[++j], max_lines);
                } else if (args[j] == "--offset" && j + 1 < args.size()) {
                    offset = parse_size_arg(args[++j], offset);
                }
            }
            return run_cli_inspect(target, hex_mode, max_lines, offset, std::cout, std::cerr);
        }
        if (arg == "--fuzzy") {
            if (i + 2 >= args.size()) {
                std::cerr << "error: --fuzzy requires <dir> <query>\n";
                return 2;
            }
            const fs::path dir = utf8_to_path(args[++i]);
            const std::string_view query = args[++i];
            std::size_t limit = 25;
            for (std::size_t j = i + 1; j < args.size(); ++j) {
                if (args[j] == "--limit" && j + 1 < args.size()) {
                    limit = parse_size_arg(args[++j], limit);
                }
            }
            return run_cli_fuzzy(dir, query, limit, std::cout, std::cerr);
        }
        if (arg == "--tree") {
            if (i + 1 >= args.size()) {
                std::cerr << "error: --tree requires <dir>\n";
                return 2;
            }
            const fs::path dir = utf8_to_path(args[++i]);
            std::size_t depth = 3;
            bool show_hidden = false;
            for (std::size_t j = i + 1; j < args.size(); ++j) {
                if (args[j] == "--depth" && j + 1 < args.size()) {
                    depth = parse_size_arg(args[++j], depth);
                } else if (args[j] == "--hidden") {
                    show_hidden = true;
                }
            }
            return run_cli_tree(dir, depth, show_hidden, std::cout, std::cerr);
        }
        if (arg.starts_with('-')) {
            std::cerr << "error: unknown option '" << arg << "'. Use --help for usage.\n";
            return 2;
        }
        positional.push_back(arg);
    }

    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    const fs::path left_dir = positional.size() >= 1 ? utf8_to_path(positional[0]) : cwd;
    const fs::path right_dir = positional.size() >= 2 ? utf8_to_path(positional[1]) : left_dir;

    CommanderApp app(left_dir, right_dir, theme);
    const int rc = app.run_interactive();
    if (rc != 0) {
        std::cerr << "commander-26: interactive TUI requires an interactive terminal (TTY).\n"
                  << "Tip: use --inspect, --fuzzy, --tree, or --help for non-interactive CLI mode.\n";
    }
    return rc;
}
