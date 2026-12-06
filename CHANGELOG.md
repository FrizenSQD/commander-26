# Changelog

All notable changes to **commander-26** are documented in this file.

## [1.0.0] - 2026-12-06

### Added
- **Dual-pane TUI file manager** built from scratch in pure C++23 with zero external dependencies and a flicker-free double-buffered TrueColor ANSI renderer (`DEC mode 2026` synchronized updates + cell-level diffing).
- **Three built-in TrueColor themes** (`F9` / `--theme`): `classic-nc` (modernized 1986 Norton Commander cobalt blue, cyan cursor, gold highlights), `obsidian-26` (dark charcoal with electric teal and amber), and `amber-crt` (retro phosphor amber CRT).
- **Smart DP subsequence fuzzy matcher** with consecutive streak, word-boundary, `camelCase`, and prefix bonuses plus character-index highlighting for both live `/` pane filtering and `Ctrl+P` global Quick-Jump across subdirectories.
- **Built-in dual-mode file inspector (`F3` / `F4`)**:
  - Text & code viewer with line numbers, UTF-8 handling, and multi-language syntax coloring (`C/C++`, `Python`, `JavaScript/TS`, `Rust`, `Go`, `JSON`, `Markdown`, `Shell`, `Config`).
  - Classic 16-byte Hex-Dump inspector (`OFFSET | 16 HEX BYTES | ASCII`) with automatic binary detection and instant `H`/`Tab` mode switching.
- **Git repository status badges**: fast `.git/HEAD` branch reader plus graceful `git status --porcelain` per-file and parent-folder status badges (`M`, `A`, `?`, `!`, `D`, `R`).
- **Safe filesystem operations**: copy (`F5`) with conflict checks and self-copy prevention, move/rename (`F6`) with cross-device fallback, directory creation (`F7`) with filename validation, delete (`F8`) with confirmation dialog and filesystem-root guardrails, plus recursive directory size analysis (`F2`).
- **Persistent directory bookmarks (`Ctrl+B`)** stored in `~/.commander26-bookmarks`.
- **Scriptable non-interactive CLI modes**: `--inspect <file> [--hex]`, `--fuzzy <dir> <query>`, `--tree <dir>`, `--version`, and `--help`.
- **Cross-platform raw terminal layer**: native Windows Console Virtual Terminal + `ReadConsoleInputW` and POSIX `termios` + `ioctl` + `SIGWINCH`.
- **Automated C++23 test suite**: 25 standalone unit and integration tests compiling cleanly with `-Wall -Wextra -Werror`.
