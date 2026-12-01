#ifdef BOTW_COMPANION
#include "PictureFont.h"

#include <utility>

namespace
{
    constexpr size_t HeaderSize = 10; // "BFNT", capital height, line height (not used) and number of letters
    constexpr size_t GlyphSize = 10;  // before its pixels
}

bool PictureFont::Parse(const std::vector<uint8_t>& bytes, Data& data)
{
    data = Data();
    const auto u16 = [&](size_t at) { return static_cast<int>(bytes[at] | (bytes[at + 1] << 8)); };
    if (bytes.size() < HeaderSize || bytes[0] != 'B' || bytes[1] != 'F' || bytes[2] != 'N' || bytes[3] != 'T')
        return false;

    Data read;
    read.capital = u16(4);
    const int count = u16(8);
    if (read.capital == 0 || count == 0)
        return false;
    size_t at = HeaderSize;
    for (int i = 0; i < count; ++i)
    {
        if (bytes.size() - at < GlyphSize)
            return false;
        const uint32_t code = static_cast<uint32_t>(u16(at)) | (static_cast<uint32_t>(u16(at + 2)) << 16);
        Glyph glyph;
        glyph.width = bytes[at + 4];
        glyph.height = bytes[at + 5];
        glyph.left = static_cast<int8_t>(bytes[at + 6]);
        glyph.top = static_cast<int8_t>(bytes[at + 7]);
        glyph.advance = bytes[at + 8];
        at += GlyphSize;
        const size_t size = static_cast<size_t>(glyph.width) * static_cast<size_t>(glyph.height);
        if (bytes.size() - at < size)
            return false;
        const auto first = bytes.begin() + static_cast<std::ptrdiff_t>(at);
        glyph.pixels.assign(first, first + static_cast<std::ptrdiff_t>(size));
        at += size;
        read.glyphs[code] = std::move(glyph);
    }
    if (at != bytes.size())
        return false;
    data = std::move(read);
    return true;
}
#endif
