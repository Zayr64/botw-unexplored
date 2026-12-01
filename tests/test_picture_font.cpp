// The reader of the game's fonts (made by compendium/tools/gen_game_font.py), with a made-up one: a whole file is read,
// and anything else leaves nothing, so that the app keeps the console's font.
#include <cassert>
#include <cstdint>
#include <vector>

#include "PictureFont.h"

namespace
{
    void PutU16(std::vector<uint8_t>& out, int value)
    {
        out.push_back(static_cast<uint8_t>(value & 0xFF));
        out.push_back(static_cast<uint8_t>(value >> 8));
    }

    void PutGlyph(std::vector<uint8_t>& out, uint32_t code, int width, int height, int left, int top, int advance)
    {
        PutU16(out, static_cast<int>(code & 0xFFFF));
        PutU16(out, static_cast<int>(code >> 16));
        for (int value : {width, height, left & 0xFF, top & 0xFF, advance, 0})
            out.push_back(static_cast<uint8_t>(value));
        for (int i = 0; i < width * height; ++i)
            out.push_back(static_cast<uint8_t>(10 + i));
    }
}

int main()
{
    std::vector<uint8_t> file = {'B', 'F', 'N', 'T'};
    PutU16(file, 24);
    PutU16(file, 39);
    PutU16(file, 3);
    PutGlyph(file, 'H', 2, 3, 1, 24, 20);
    PutGlyph(file, ' ', 0, 0, 0, 0, 9);         // no picture
    PutGlyph(file, 0x2013, 4, 1, -2, -5, 17);   // a code past one byte, and negative offsets

    PictureFont::Data data;
    assert(PictureFont::Parse(file, data));
    assert(data.capital == 24 && data.glyphs.size() == 3);
    const PictureFont::Glyph& h = data.glyphs.at('H');
    assert(h.width == 2 && h.height == 3 && h.left == 1 && h.top == 24 && h.advance == 20);
    assert(h.pixels == std::vector<uint8_t>({10, 11, 12, 13, 14, 15}));
    assert(data.glyphs.at(' ').pixels.empty() && data.glyphs.at(' ').advance == 9);
    const PictureFont::Glyph& dash = data.glyphs.at(0x2013);
    assert(dash.left == -2 && dash.top == -5 && dash.advance == 17 && dash.pixels.size() == 4);

    // Cut short anywhere, nothing is left of it (not even of the font read before)
    for (size_t size = 0; size < file.size(); ++size)
    {
        PictureFont::Data cut = data;
        assert(!PictureFont::Parse(std::vector<uint8_t>(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(size)), cut));
        assert(cut.capital == 0 && cut.glyphs.empty());
    }
    // With something after it, of another kind, without letters or with no height for the capitals
    const auto refused = [&](size_t at, uint8_t value)
    {
        std::vector<uint8_t> changed = file;
        if (at < changed.size())
            changed[at] = value;
        else
            changed.push_back(value);
        PictureFont::Data other;
        return !PictureFont::Parse(changed, other) && other.glyphs.empty();
    };
    assert(refused(file.size(), 0));
    assert(refused(0, 'X'));
    assert(refused(4, 0));
    assert(refused(8, 0));
    assert(refused(8, 4)); // more letters than there are
    assert(refused(8, 2)); // and fewer
    return 0;
}
