// Holyland's own words in the game's font (port/include/port/own_text.h): a translation as the codes of the disc's
// sheets, or the English where the sheets lack one of its letters; and the game's own codes as UTF-8
#include "port/own_text.h"

#include <cstring>
#include <string_view>

#include "../gs/shared/jp_font_cells_data.h"

namespace {

// The European sheets' cells past ASCII's (font_sheet.cpp's set at their top): ß, ¡, the capitals from 145, the
// small letters from 167, ¿
constexpr std::u32string_view european_capitals = U"ÁÀÄÂÇÉÈÊËÍÌÏÎÑÓÒÖÔÚÙÜÛ";
constexpr std::u32string_view european_small = U"áàäâçéèêëíìïîñóòöôúùüû";

// The Japanese sheet's codes: page 0's cells from 75 (the kana, signs and kanji), page 1's from 625, and cell 72's
// full-width space (tools/jp_font_cells.py)
constexpr int japanese_menu_first = 75, japanese_second_first = 625, japanese_space = 72;

// The Japanese sheet's cells 0 to 71, full-width Latin, which the disc's messages use here and there
constexpr std::u32string_view japanese_latin =
    U"0123456789(),.:<>*-+abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";

constexpr char32_t empty_cell = 1; // (the tables' mark of a cell with no character)

// The European sheets' whole cells with a letter (font_sheet.cpp's sixth set; "Œil sombre", "Dwellers’ Map"): a run of
// cells from each first
struct CellRun {
    int first;
    std::u32string_view characters;
};
constexpr CellRun european_whole[] = {
    {157, U"Ä"}, {160, U"É"}, {175, U"Ü"}, {177, U"áàäâçéèêëíìïîñóòöôúùüûß¿"},
    {227, U"¡œŒ°"}, {236, U"!?"}, {243, U"/"}, {250, U"&…’®@"},
};

constexpr int code_line_break = 0x8000, code_end = 0xFFFF;

constexpr int none = -1;

// The next character of UTF-8 text at `at`, moved past it; '?' for a byte that starts none
char32_t next_character(const char *&at) {
    const auto *p = reinterpret_cast<const unsigned char *>(at);
    unsigned c = p[0];
    int length = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
    if (length == 0) {
        at++;
        return U'?';
    }
    for (int k = 1; k < length; k++) {
        if ((p[k] & 0xC0) != 0x80) {
            at += k;
            return U'?';
        }
    }
    at += length;
    if (length == 1) {
        return c;
    }
    c &= 0x7Fu >> length;
    for (int k = 1; k < length; k++) {
        c = (c << 6) | (p[k] & 0x3Fu);
    }
    return c;
}

int place_in(std::u32string_view list, char32_t c) {
    size_t at = list.find(c);
    return at == std::u32string_view::npos ? none : int(at);
}

// A character's code in the font; none when the font has no cell for it
int code_of(char32_t c, OwnTextFont font) {
    if (c >= 0x20 && c < 0x7F) {
        return 0x0800 | int(c - 0x20); // (the half-width set: every release's)
    }
    if (font == OWN_TEXT_FONT_EUROPEAN) {
        switch (c) {
        case U'ß': return 0x0800 | 134;
        case U'¡': return 0x0800 | 135;
        case U'¿': return 0x0800 | 189;
        default: break;
        }
        if (int n = place_in(european_capitals, c); n != none) {
            return 0x0800 | (145 + n);
        }
        if (int n = place_in(european_small, c); n != none) {
            return 0x0800 | (167 + n);
        }
        return none;
    }
    if (font == OWN_TEXT_FONT_JAPANESE) {
        if (c == U'　') {
            return japanese_space;
        }
        if (c == empty_cell) {
            return none;
        }
        if (int n = place_in(pcr::jp_font_cells::menu_page, c); n != none) {
            return japanese_menu_first + n;
        }
        if (int n = place_in(pcr::jp_font_cells::second_page, c); n != none) {
            return japanese_second_first + n;
        }
    }
    return none;
}

bool drawable(const char *text, OwnTextFont font) {
    for (const char *at = text; *at != '\0';) {
        if (code_of(next_character(at), font) == none) {
            return false;
        }
    }
    return true;
}

// list's character at `at`, 0 past its ends
char32_t character_at(std::u32string_view list, int at) {
    return at >= 0 && size_t(at) < list.size() ? list[size_t(at)] : 0;
}

// The character of cell `cell` of the half-width set (codes 0x08xx); 0 for none
char32_t half_width_character(int cell, OwnTextFont font) {
    if (cell < 0x7F - 0x20) {
        return char32_t(cell + 0x20);
    }
    if (font != OWN_TEXT_FONT_EUROPEAN) {
        return 0;
    }
    switch (cell) {
    case 134: return U'ß';
    case 135: return U'¡';
    case 189: return U'¿';
    default: break;
    }
    char32_t capital = character_at(european_capitals, cell - 145);
    return capital != 0 ? capital : character_at(european_small, cell - 167);
}

// The character of a Japanese sheet's whole cell; 0 for none
char32_t japanese_character(int code) {
    if (code == japanese_space) {
        return U'　';
    }
    char32_t c = code < japanese_space           ? character_at(japanese_latin, code)
                 : code < japanese_second_first ? character_at(pcr::jp_font_cells::menu_page, code - japanese_menu_first)
                                                : character_at(pcr::jp_font_cells::second_page, code - japanese_second_first);
    return c == empty_cell ? 0 : c;
}

// The character of a European sheet's whole cell; 0 for none
char32_t european_character(int code) {
    for (const CellRun &run : european_whole) {
        if (char32_t c = character_at(run.characters, code - run.first); c != 0) {
            return c;
        }
    }
    return 0;
}

// code_of's reverse: the character a code of the game's text shows; 0 for none (padding, a code the font lacks)
char32_t character_of(int code, OwnTextFont font) {
    if (code == 0) {
        return 0;
    }
    if (code == code_line_break) {
        return U' ';
    }
    if ((code & 0xFF00) == 0x0800) {
        return half_width_character(code & 0xFF, font);
    }
    switch (font) {
    case OWN_TEXT_FONT_JAPANESE: return japanese_character(code);
    case OWN_TEXT_FONT_EUROPEAN: return european_character(code);
    case OWN_TEXT_FONT_USA: break;
    }
    return 0;
}

// c as UTF-8 into out, and its bytes (every character of the sheets is below U+10000)
size_t put_utf8(char32_t c, char (&out)[GAME_TEXT_CODE_BYTES]) {
    if (c < 0x80) {
        out[0] = char(c);
        return 1;
    }
    if (c < 0x800) {
        out[0] = char(0xC0 | (c >> 6));
        out[1] = char(0x80 | (c & 0x3F));
        return 2;
    }
    out[0] = char(0xE0 | (c >> 12));
    out[1] = char(0x80 | ((c >> 6) & 0x3F));
    out[2] = char(0x80 | (c & 0x3F));
    return 3;
}

} // namespace

extern "C" size_t game_text_in(const unsigned short *codes, int count, OwnTextFont font, char *out, size_t size) {
    if (out == nullptr || size == 0) {
        return 0;
    }
    size_t n = 0;
    for (int i = 0; codes != nullptr && i < count && codes[i] != code_end; i++) {
        char32_t c = character_of(codes[i], font);
        if (c == 0) {
            continue;
        }
        char bytes[GAME_TEXT_CODE_BYTES];
        size_t length = put_utf8(c, bytes);
        if (n + length >= size) {
            break;
        }
        std::memcpy(out + n, bytes, length);
        n += length;
    }
    out[n] = '\0';
    return n;
}

extern "C" int own_glyphs_in(const char *english, DiscLanguage language, OwnTextFont font, unsigned short *out,
                             int room) {
    if (out == nullptr || room <= 0) {
        return 0;
    }
    const char *text = own_text_in(english, language);
    if (text == nullptr) {
        text = "";
    }
    if (!drawable(text, font)) {
        text = english != nullptr ? english : "";
    }
    int n = 0;
    for (const char *at = text; *at != '\0' && n + 1 < room;) {
        int code = code_of(next_character(at), font);
        out[n++] = (unsigned short)(code != none ? code : 0x0800 | ('?' - 0x20));
    }
    out[n] = 0xFFFF;
    return n;
}
