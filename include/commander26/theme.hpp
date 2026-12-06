#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace commander26 {

struct Rgb {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;

    constexpr bool operator==(const Rgb&) const noexcept = default;
};

struct Style {
    Rgb fg{230, 230, 230};
    Rgb bg{15, 23, 42};
    bool bold = false;
    bool dim = false;
    bool underline = false;

    constexpr bool operator==(const Style&) const noexcept = default;
};

enum class ThemeId {
    ClassicNC,
    Obsidian26,
    AmberCRT,
};

struct ThemePalette {
    ThemeId id;
    std::string_view id_name;
    std::string_view display_name;
    std::string_view description;

    Style app_bg;
    Style header_bar;
    Style header_accent;
    Style border_active;
    Style border_inactive;
    Style pane_title_active;
    Style pane_title_inactive;
    Style column_header;

    Style entry_file;
    Style entry_dir;
    Style entry_exec;
    Style entry_symlink;
    Style entry_hidden;
    Style entry_selected;
    Style cursor_active;
    Style cursor_inactive;
    Style fuzzy_match_hl;
    Style fuzzy_match_cursor;

    Style git_branch;
    Style git_modified;
    Style git_added;
    Style git_untracked;
    Style git_conflict;

    Style status_bar;
    Style status_accent;
    Style filter_prompt;
    Style keybar_num;
    Style keybar_label;

    Style modal_border;
    Style modal_bg;
    Style modal_title;
    Style danger_accent;

    Style syntax_plain;
    Style syntax_keyword;
    Style syntax_type;
    Style syntax_string;
    Style syntax_comment;
    Style syntax_number;
    Style syntax_preproc;
    Style syntax_lineno;

    Style hex_offset;
    Style hex_bytes;
    Style hex_ascii;
};

namespace detail {

inline constexpr Rgb kNcNavy{10, 29, 86};
inline constexpr Rgb kNcDeepNavy{7, 19, 58};
inline constexpr Rgb kNcCyan{0, 180, 216};
inline constexpr Rgb kNcBrightCyan{144, 224, 239};
inline constexpr Rgb kNcGold{255, 209, 102};
inline constexpr Rgb kNcWhite{248, 250, 252};
inline constexpr Rgb kNcSteel{148, 179, 214};
inline constexpr Rgb kNcGreen{82, 235, 168};
inline constexpr Rgb kNcCoral{255, 107, 107};
inline constexpr Rgb kNcDarkInk{5, 16, 46};

inline constexpr ThemePalette kThemeClassicNC{
    ThemeId::ClassicNC,
    "classic-nc",
    "Classic NC",
    "Iconic 1986 Norton Commander cobalt blue, cyan cursor, and gold highlights modernized in TrueColor",
    /*app_bg*/ {kNcBrightCyan, kNcNavy, false, false, false},
    /*header_bar*/ {kNcDarkInk, kNcCyan, true, false, false},
    /*header_accent*/ {kNcGold, kNcDeepNavy, true, false, false},
    /*border_active*/ {kNcBrightCyan, kNcNavy, true, false, false},
    /*border_inactive*/ {kNcSteel, kNcNavy, false, false, false},
    /*pane_title_active*/ {kNcDarkInk, kNcBrightCyan, true, false, false},
    /*pane_title_inactive*/ {kNcBrightCyan, kNcDeepNavy, false, false, false},
    /*column_header*/ {kNcGold, kNcNavy, true, false, false},
    /*entry_file*/ {kNcBrightCyan, kNcNavy, false, false, false},
    /*entry_dir*/ {kNcWhite, kNcNavy, true, false, false},
    /*entry_exec*/ {kNcGreen, kNcNavy, true, false, false},
    /*entry_symlink*/ {Rgb{202, 240, 248}, kNcNavy, false, false, true},
    /*entry_hidden*/ {kNcSteel, kNcNavy, false, true, false},
    /*entry_selected*/ {kNcGold, kNcNavy, true, false, false},
    /*cursor_active*/ {kNcDarkInk, kNcCyan, true, false, false},
    /*cursor_inactive*/ {kNcWhite, Rgb{26, 58, 126}, false, false, false},
    /*fuzzy_match_hl*/ {kNcGold, kNcNavy, true, false, true},
    /*fuzzy_match_cursor*/ {kNcWhite, Rgb{0, 119, 182}, true, false, true},
    /*git_branch*/ {kNcGold, kNcDeepNavy, true, false, false},
    /*git_modified*/ {kNcGold, kNcNavy, true, false, false},
    /*git_added*/ {kNcGreen, kNcNavy, true, false, false},
    /*git_untracked*/ {Rgb{180, 205, 255}, kNcNavy, false, false, false},
    /*git_conflict*/ {kNcCoral, kNcNavy, true, false, false},
    /*status_bar*/ {kNcWhite, kNcDeepNavy, false, false, false},
    /*status_accent*/ {kNcGold, kNcDeepNavy, true, false, false},
    /*filter_prompt*/ {kNcDarkInk, kNcGold, true, false, false},
    /*keybar_num*/ {kNcWhite, Rgb{6, 12, 28}, true, false, false},
    /*keybar_label*/ {kNcDarkInk, kNcCyan, false, false, false},
    /*modal_border*/ {kNcGold, kNcDeepNavy, true, false, false},
    /*modal_bg*/ {kNcWhite, kNcDeepNavy, false, false, false},
    /*modal_title*/ {kNcDarkInk, kNcGold, true, false, false},
    /*danger_accent*/ {kNcWhite, Rgb{185, 28, 28}, true, false, false},
    /*syntax_plain*/ {kNcWhite, kNcDeepNavy, false, false, false},
    /*syntax_keyword*/ {kNcGold, kNcDeepNavy, true, false, false},
    /*syntax_type*/ {kNcBrightCyan, kNcDeepNavy, true, false, false},
    /*syntax_string*/ {kNcGreen, kNcDeepNavy, false, false, false},
    /*syntax_comment*/ {kNcSteel, kNcDeepNavy, false, true, false},
    /*syntax_number*/ {Rgb{255, 179, 193}, kNcDeepNavy, false, false, false},
    /*syntax_preproc*/ {Rgb{199, 146, 234}, kNcDeepNavy, true, false, false},
    /*syntax_lineno*/ {kNcSteel, kNcDeepNavy, false, true, false},
    /*hex_offset*/ {kNcGold, kNcDeepNavy, true, false, false},
    /*hex_bytes*/ {kNcBrightCyan, kNcDeepNavy, false, false, false},
    /*hex_ascii*/ {kNcGreen, kNcDeepNavy, false, false, false},
};

inline constexpr Rgb kObsBg{18, 21, 28};
inline constexpr Rgb kObsPanel{24, 28, 38};
inline constexpr Rgb kObsTeal{20, 184, 166};
inline constexpr Rgb kObsAmber{245, 158, 11};
inline constexpr Rgb kObsText{226, 232, 240};
inline constexpr Rgb kObsMuted{115, 130, 152};
inline constexpr Rgb kObsBorderDim{58, 67, 84};
inline constexpr Rgb kObsDarkInk{12, 16, 24};
inline constexpr Rgb kObsEmerald{52, 211, 153};
inline constexpr Rgb kObsRose{251, 113, 133};

inline constexpr ThemePalette kThemeObsidian26{
    ThemeId::Obsidian26,
    "obsidian-26",
    "Obsidian 26",
    "Modern charcoal surface with electric teal focus and warm amber highlights",
    /*app_bg*/ {kObsText, kObsBg, false, false, false},
    /*header_bar*/ {kObsText, kObsPanel, true, false, false},
    /*header_accent*/ {kObsDarkInk, kObsAmber, true, false, false},
    /*border_active*/ {kObsTeal, kObsBg, true, false, false},
    /*border_inactive*/ {kObsBorderDim, kObsBg, false, false, false},
    /*pane_title_active*/ {kObsDarkInk, kObsTeal, true, false, false},
    /*pane_title_inactive*/ {kObsMuted, kObsPanel, false, false, false},
    /*column_header*/ {kObsAmber, kObsBg, true, false, false},
    /*entry_file*/ {kObsText, kObsBg, false, false, false},
    /*entry_dir*/ {Rgb{94, 234, 212}, kObsBg, true, false, false},
    /*entry_exec*/ {kObsEmerald, kObsBg, true, false, false},
    /*entry_symlink*/ {Rgb{167, 139, 250}, kObsBg, false, false, true},
    /*entry_hidden*/ {kObsMuted, kObsBg, false, true, false},
    /*entry_selected*/ {kObsAmber, kObsBg, true, false, false},
    /*cursor_active*/ {kObsDarkInk, kObsTeal, true, false, false},
    /*cursor_inactive*/ {kObsText, Rgb{40, 48, 64}, false, false, false},
    /*fuzzy_match_hl*/ {kObsAmber, kObsBg, true, false, true},
    /*fuzzy_match_cursor*/ {kObsText, Rgb{15, 118, 110}, true, false, true},
    /*git_branch*/ {kObsAmber, kObsPanel, true, false, false},
    /*git_modified*/ {kObsAmber, kObsBg, true, false, false},
    /*git_added*/ {kObsEmerald, kObsBg, true, false, false},
    /*git_untracked*/ {Rgb{147, 197, 253}, kObsBg, false, false, false},
    /*git_conflict*/ {kObsRose, kObsBg, true, false, false},
    /*status_bar*/ {kObsText, kObsPanel, false, false, false},
    /*status_accent*/ {kObsTeal, kObsPanel, true, false, false},
    /*filter_prompt*/ {kObsDarkInk, kObsAmber, true, false, false},
    /*keybar_num*/ {kObsAmber, kObsBg, true, false, false},
    /*keybar_label*/ {kObsText, kObsPanel, false, false, false},
    /*modal_border*/ {kObsTeal, kObsPanel, true, false, false},
    /*modal_bg*/ {kObsText, kObsPanel, false, false, false},
    /*modal_title*/ {kObsDarkInk, kObsAmber, true, false, false},
    /*danger_accent*/ {kObsText, Rgb{190, 18, 60}, true, false, false},
    /*syntax_plain*/ {kObsText, kObsPanel, false, false, false},
    /*syntax_keyword*/ {Rgb{192, 132, 252}, kObsPanel, true, false, false},
    /*syntax_type*/ {Rgb{56, 189, 248}, kObsPanel, true, false, false},
    /*syntax_string*/ {kObsEmerald, kObsPanel, false, false, false},
    /*syntax_comment*/ {kObsMuted, kObsPanel, false, true, false},
    /*syntax_number*/ {kObsAmber, kObsPanel, false, false, false},
    /*syntax_preproc*/ {kObsRose, kObsPanel, true, false, false},
    /*syntax_lineno*/ {kObsMuted, kObsPanel, false, true, false},
    /*hex_offset*/ {kObsAmber, kObsPanel, true, false, false},
    /*hex_bytes*/ {Rgb{94, 234, 212}, kObsPanel, false, false, false},
    /*hex_ascii*/ {kObsText, kObsPanel, false, false, false},
};

inline constexpr Rgb kCrtBg{18, 12, 4};
inline constexpr Rgb kCrtPanel{30, 20, 6};
inline constexpr Rgb kCrtAmber{255, 176, 0};
inline constexpr Rgb kCrtBright{255, 224, 130};
inline constexpr Rgb kCrtDim{148, 98, 18};
inline constexpr Rgb kCrtMid{214, 142, 16};
inline constexpr Rgb kCrtInk{20, 12, 2};
inline constexpr Rgb kCrtAlert{255, 92, 51};

inline constexpr ThemePalette kThemeAmberCRT{
    ThemeId::AmberCRT,
    "amber-crt",
    "Amber CRT",
    "Warm monochrome phosphor terminal inspired by classic 1980s amber CRT displays",
    /*app_bg*/ {kCrtAmber, kCrtBg, false, false, false},
    /*header_bar*/ {kCrtInk, kCrtAmber, true, false, false},
    /*header_accent*/ {kCrtBright, kCrtPanel, true, false, false},
    /*border_active*/ {kCrtBright, kCrtBg, true, false, false},
    /*border_inactive*/ {kCrtDim, kCrtBg, false, false, false},
    /*pane_title_active*/ {kCrtInk, kCrtBright, true, false, false},
    /*pane_title_inactive*/ {kCrtMid, kCrtPanel, false, false, false},
    /*column_header*/ {kCrtBright, kCrtBg, true, false, false},
    /*entry_file*/ {kCrtAmber, kCrtBg, false, false, false},
    /*entry_dir*/ {kCrtBright, kCrtBg, true, false, false},
    /*entry_exec*/ {kCrtBright, kCrtBg, true, false, true},
    /*entry_symlink*/ {kCrtMid, kCrtBg, false, false, true},
    /*entry_hidden*/ {kCrtDim, kCrtBg, false, true, false},
    /*entry_selected*/ {Rgb{255, 245, 200}, kCrtPanel, true, false, false},
    /*cursor_active*/ {kCrtInk, kCrtAmber, true, false, false},
    /*cursor_inactive*/ {kCrtBright, Rgb{66, 44, 10}, false, false, false},
    /*fuzzy_match_hl*/ {Rgb{255, 248, 210}, kCrtBg, true, false, true},
    /*fuzzy_match_cursor*/ {kCrtBright, Rgb{92, 58, 8}, true, false, true},
    /*git_branch*/ {kCrtBright, kCrtPanel, true, false, false},
    /*git_modified*/ {kCrtBright, kCrtBg, true, false, false},
    /*git_added*/ {kCrtAmber, kCrtBg, true, false, false},
    /*git_untracked*/ {kCrtDim, kCrtBg, false, false, false},
    /*git_conflict*/ {kCrtAlert, kCrtBg, true, false, false},
    /*status_bar*/ {kCrtAmber, kCrtPanel, false, false, false},
    /*status_accent*/ {kCrtBright, kCrtPanel, true, false, false},
    /*filter_prompt*/ {kCrtInk, kCrtBright, true, false, false},
    /*keybar_num*/ {kCrtBright, kCrtBg, true, false, false},
    /*keybar_label*/ {kCrtInk, kCrtMid, false, false, false},
    /*modal_border*/ {kCrtBright, kCrtPanel, true, false, false},
    /*modal_bg*/ {kCrtAmber, kCrtPanel, false, false, false},
    /*modal_title*/ {kCrtInk, kCrtBright, true, false, false},
    /*danger_accent*/ {kCrtInk, kCrtAlert, true, false, false},
    /*syntax_plain*/ {kCrtAmber, kCrtPanel, false, false, false},
    /*syntax_keyword*/ {kCrtBright, kCrtPanel, true, false, false},
    /*syntax_type*/ {Rgb{255, 200, 75}, kCrtPanel, true, false, false},
    /*syntax_string*/ {Rgb{255, 236, 179}, kCrtPanel, false, false, false},
    /*syntax_comment*/ {kCrtDim, kCrtPanel, false, true, false},
    /*syntax_number*/ {kCrtBright, kCrtPanel, false, false, false},
    /*syntax_preproc*/ {kCrtMid, kCrtPanel, true, false, false},
    /*syntax_lineno*/ {kCrtDim, kCrtPanel, false, true, false},
    /*hex_offset*/ {kCrtBright, kCrtPanel, true, false, false},
    /*hex_bytes*/ {kCrtAmber, kCrtPanel, false, false, false},
    /*hex_ascii*/ {Rgb{255, 236, 179}, kCrtPanel, false, false, false},
};

} // namespace detail

inline const ThemePalette& get_theme(ThemeId id) noexcept {
    switch (id) {
        case ThemeId::ClassicNC:
            return detail::kThemeClassicNC;
        case ThemeId::Obsidian26:
            return detail::kThemeObsidian26;
        case ThemeId::AmberCRT:
            return detail::kThemeAmberCRT;
    }
    return detail::kThemeClassicNC;
}

inline constexpr ThemeId next_theme(ThemeId id) noexcept {
    switch (id) {
        case ThemeId::ClassicNC:
            return ThemeId::Obsidian26;
        case ThemeId::Obsidian26:
            return ThemeId::AmberCRT;
        case ThemeId::AmberCRT:
            return ThemeId::ClassicNC;
    }
    return ThemeId::ClassicNC;
}

inline std::optional<ThemeId> parse_theme_id(std::string_view name) noexcept {
    if (name == "classic-nc" || name == "nc" || name == "classic") {
        return ThemeId::ClassicNC;
    }
    if (name == "obsidian-26" || name == "obsidian" || name == "dark") {
        return ThemeId::Obsidian26;
    }
    if (name == "amber-crt" || name == "amber" || name == "crt") {
        return ThemeId::AmberCRT;
    }
    return std::nullopt;
}

inline constexpr std::array<ThemeId, 3> all_themes() noexcept {
    return {ThemeId::ClassicNC, ThemeId::Obsidian26, ThemeId::AmberCRT};
}

} // namespace commander26
