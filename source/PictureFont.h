#pragma once

#ifdef BOTW_COMPANION
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

// One of the game's own fonts, whose letters are pictures, as compendium/tools/gen_game_font.py writes it on the PC from
// the user's dump. It is the game's: it only goes on the SD card, never into the app or the repository.
namespace PictureFont
{
    struct Glyph
    {
        int width = 0;
        int height = 0;
        int left = 0;    // from the pen to the picture
        int top = 0;     // from the baseline up to the top of the picture
        int advance = 0; // to the next letter
        std::vector<uint8_t> pixels; // coverage, row by row from the top
    };

    struct Data
    {
        int capital = 0; // the height of a capital letter
        std::map<uint32_t, Glyph> glyphs;
    };

    // False, leaving `data` empty, when the bytes are not one whole file of these (cut short, or with more after it).
    bool Parse(const std::vector<uint8_t>& bytes, Data& data);
}
#endif
