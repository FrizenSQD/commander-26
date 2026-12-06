# commander-26

[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C?style=flat-square&logo=cplusplus)](https://en.cppreference.com/w/cpp/23)
[![Dependencies](https://img.shields.io/badge/dependencies-zero-2ea44f?style=flat-square)](Makefile)
[![Platform](https://img.shields.io/badge/platform-Windows%20%7C%20Linux%20%7C%20macOS-6e5494?style=flat-square)](.github/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-f59e0b?style=flat-square)](LICENSE)

**A zero-dependency C++23 reimagining of the legendary 1986 Norton Commander / Midnight Commander dual-pane file manager — engineered for 2026 terminals.**

---

## Why Reimagine Norton Commander in 2026?

Forty years after **Norton Commander (1986)** defined high-speed keyboard-first file management, modern developers live in GPU-accelerated TrueColor terminals (`Windows Terminal`, `Ghostty`, `WezTerm`, `Kitty`, `Alacritty`), polyglot Git repositories, and remote SSH sessions. Yet classic commanders often carry heavy ncurses/GLib dependencies, dated 16-color palettes, or lack instant fuzzy navigation and binary inspection.

**commander-26** keeps the unmistakable muscle memory of dual-pane file management (`Tab`, `Space`, `F1–F10`) while bringing it squarely into 2026:

- **Zero external libraries** — pure C++23 STL (`<filesystem>`, `<ranges>`, `<format>`, `<chrono>`) + thin native Windows Console VT / POSIX `termios` terminal bindings.
- **Flicker-free double-buffered TrueColor renderer** — cell-level diffing wrapped in `DEC mode 2026` synchronized frames for tear-free updates on both Windows 11 and Linux/macOS.
- **Instant fuzzy workflows** — DP-scored subsequence matching with word-boundary and `camelCase` bonuses powers live `/` filtering and `Ctrl+P` cross-directory Quick-Jump.
- **Developer-native visibility** — live Git branch and per-file `M`/`A`/`?`/`!` badges, recursive directory size analysis, syntax-highlighted text inspection, and a classic 16-byte Hex-Dump viewer.
- **Dual personality (TUI + CLI)** — launch it interactively or script its fuzzy finder, tree renderer, and text/hex inspector directly in CI pipelines and shell scripts.

```text
 COMMANDER-26 v1.0.0  [Theme: Classic NC]  git:main *2 ?1                       Free: 142.8 GiB
╔═══════ /workspace/commander-26 [Name↑] ═══════╗┌──────── /workspace/releases [Name↑] ────────┐
║   Name                    Size     Modified   ║│   Name                    Size     Modified │
║   ..                   <UP-DIR>               ║│   ..                   <UP-DIR>             │
║   include/                <DIR> 2026-12-06    ║│   v1.0.0/                 <DIR> 2026-12-06  │
║ M src/                    <DIR> 2026-12-06    ║│   checksums.sha256        256 B 2026-12-06  │
║   tests/                  <DIR> 2026-12-06    ║│   notes.md              1.8 KiB 2026-12-06  │
║*M ui.cpp               24.1 KiB 2026-12-06    ║│                                             │
║ ? scratch.bin           4.0 KiB 2026-12-06    ║│                                             │
║   Makefile              1.1 KiB 2026-12-06    ║│                                             │
║   README.md             5.4 KiB 2026-12-06    ║│                                             │
╚═ 1 selected (24.1 KiB) ═══════════════════════╝└─ 3 items ───────────────────────────────────┘
 Ready | Tab: switch pane | /: fuzzy filter | Ctrl+P: quick-jump     -rw-r--r-- | ui.cpp
F1Help  F2Info  F3View  F4Hex   F5Copy  F6Move  F7Mkdir F8Del   F9Theme F10Quit
```

---

## Features

- **Dual-Pane Commander Layout**: Side-by-side independent panes with double-line active focus border, sorting (`Name`, `Size`, `Date`, `Ext`, ascending/descending, directories-first), hidden-file toggle, and multi-select checkboxes (`Space`/`Insert`).
- **Smart Fuzzy Matching & Quick-Jump**: Optimal DP subsequence scoring (prefix, consecutive streak, `_`/`-`/`/` word-boundary, and `camelCase` bonuses) with matched character highlighting in `/` live filter and `Ctrl+P` Quick-Jump.
- **Built-In Dual-Mode File Inspector (`F3` / `F4`)**:
  - **Text/Code Mode**: Line numbers, UTF-8 handling, and syntax category coloring for C/C++, Python, JS/TS, Rust, Go, JSON, Markdown, Shell, and config files.
  - **Hex-Dump Mode**: Classic `OFFSET | 16 HEX BYTES | ASCII` binary view with automatic binary detection and one-key `H`/`Tab` toggling.
- **Git Status Integration**: Direct `.git/HEAD` parsing (instant, even without `git` on `PATH`) + optional `git status --porcelain` badges (`M`, `A`, `D`, `R`, `?`, `!`) propagated cleanly up to parent directories.
- **Safe File Operations & Guardrails**: Copy (`F5`) with conflict checks and self-recursion blocking, Move/Rename (`F6`) with cross-device fallback, Mkdir (`F7`) with filename validation, Delete (`F8`) with confirmation and root-path guardrails, plus recursive directory size analytics (`F2`).
- **Persistent Bookmarks (`Ctrl+B`)**: Quick-jump directory bookmarks saved in `~/.commander26-bookmarks`.
- **Three TrueColor Themes (`F9` / `--theme`)**:
  - `classic-nc` — modernized 1986 Norton Commander cobalt blue, cyan cursor, and gold highlights.
  - `obsidian-26` — dark charcoal surface with electric teal focus and amber accents.
  - `amber-crt` — warm monochrome phosphor terminal inspired by 1980s amber CRT displays.

---

## Keybindings

| Key | Action |
| :--- | :--- |
| `Tab` / `Shift+Tab` | Switch active pane (Left ↔ Right) |
| `↑` `↓` `PgUp` `PgDn` `Home` `End` | Navigate file list |
| `Enter` / `→` | Enter directory (or open file viewer on `Enter`) |
| `Backspace` / `←` | Navigate to parent directory (`..`) |
| `Space` / `Insert` | Toggle selection checkbox & advance cursor |
| `/` | Live fuzzy filter inside active pane (`Esc` to clear) |
| `Ctrl+P` | Global Quick-Jump fuzzy search across subdirectories |
| `Ctrl+B` | Open persistent directory bookmarks (`a` add, `d` delete) |
| `.` / `Ctrl+H` | Toggle dot/hidden files |
| `s` / `S` | Cycle sort field (`Name`/`Size`/`Date`/`Ext`) / reverse order |
| `Ctrl+R` | Refresh both panes |
| `F1` | Open keyboard help overlay |
| `F2` | Inspect file metadata or compute recursive directory size |
| `F3` | Open built-in file viewer (press `H` or `Tab` to toggle Text ↔ Hex) |
| `F4` | Open file directly in Hex-Dump inspector |
| `F5` | Copy selected/current item(s) to opposite pane |
| `F6` | Move or rename selected/current item(s) |
| `F7` | Create new directory (`mkdir`) |
| `F8` / `Delete` | Delete selected/current item(s) with confirmation dialog |
| `F9` / `t` | Cycle TrueColor theme (`classic-nc` → `obsidian-26` → `amber-crt`) |
| `F10` / `q` / `Ctrl+Q` | Quit cleanly and restore terminal state |

---

## Installation & Building

### Requirements
- A C++23 compiler: **GCC 13+** (tested with MinGW-w64 `g++ 16.2.0` on Windows 11 and `g++` on Ubuntu Linux).
- **Zero external packages** required.

### Windows (PowerShell + MinGW-w64 `g++`)

```powershell
# Build optimized stripped binary & run all tests
.\build.ps1 -Release -Test

# Build and package release binary into release-artifacts/
.\build.ps1 -Release -Test -Package
```

### Linux / macOS (GNU Make + `g++`)

```bash
make build
make test
```

---

## Usage

### Interactive Dual-Pane TUI

```bash
# Open current directory in both panes
commander-26

# Open two specific directories with the Obsidian 26 theme
commander-26 ./src ./tests --theme obsidian-26

# Retro amber CRT aesthetic
commander-26 --theme amber-crt
```

### Scriptable Non-Interactive CLI Modes

All core engines are directly accessible from scripts and CI without a TTY:

```bash
# Inspect a source file with line numbers
commander-26 --inspect src/viewer.cpp --lines 25

# Classic 16-byte Hex-Dump of any binary file
commander-26 --inspect build/commander-26.exe --hex --lines 16

# Recursive fuzzy search across a project tree
commander-26 --fuzzy . viewer --limit 10

# Render a formatted directory tree with file sizes
commander-26 --tree . --depth 2

# Version & CLI reference
commander-26 --version
commander-26 --help
```

---

## Architecture

```text
commander-26/
├── include/commander26/
│   ├── version.hpp       # Application version & metadata
│   ├── model.hpp         # FileEntry, sorting, disk space, DirSizeStats, safe FS ops
│   ├── fuzzy.hpp         # DP subsequence fuzzy matcher & Quick-Jump engine
│   ├── viewer.hpp        # UTF-8 helpers, syntax tokenizer, Text & Hex-Dump inspector
│   ├── git_status.hpp    # .git/HEAD parser & porcelain badge aggregator
│   ├── bookmarks.hpp     # Persistent ~/.commander26-bookmarks store
│   ├── theme.hpp         # 3 TrueColor 24-bit RGB palettes (header-only)
│   ├── terminal.hpp      # Cross-platform raw terminal & keyboard decoder
│   └── ui.hpp            # ScreenBuffer, PaneState, CommanderApp, CLI runners
├── src/
│   ├── fs_ops.cpp        # Filesystem listing, recursive analyzer, safe copy/move/mkdir/delete
│   ├── fuzzy.cpp         # Optimal DP fuzzy alignment + directory walker
│   ├── viewer.cpp        # Syntax highlighter + 16-byte Hex-Dump formatter
│   ├── git_status.cpp    # Git HEAD & porcelain parser with graceful fallback
│   ├── bookmarks.cpp     # Bookmark file serializer/loader
│   ├── terminal.cpp      # Win32 Console VT + ReadConsoleInputW / POSIX termios + ioctl
│   ├── ui.cpp            # Double-buffered ANSI diff renderer, modals, key handling, CLI
│   └── main.cpp          # CLI argument parser & interactive TUI entrypoint
└── tests/
    └── test_commander26.cpp  # Standalone 25-test C++23 unit & integration suite
```

---

## Running Tests

The standalone test suite compiles with `-std=c++23 -O2 -Wall -Wextra -Werror` and runs entirely inside isolated temporary sandboxes:

```powershell
# Windows
.\build.ps1 -Test
```

```bash
# Linux / macOS
make test
```

Test coverage includes fuzzy scoring & match positions, directory sorting & hidden file toggles, safe FS operations & guardrails, recursive directory size calculation, text/syntax slicing, exact Hex-Dump formatting, UTF-8 codepoint handling, Git status parsing, bookmark persistence, theme cycling, 80×24 & 120×40 ANSI `ScreenBuffer` diff rendering, interactive state transitions, and non-interactive CLI modes.

---

## License

MIT License — Copyright (c) 2026 Timur Tugarin. See [LICENSE](LICENSE) for details.
