#pragma once

#include <iosfwd>

// BotW Companion: its own options, in sdmc:/switch/botw-companion/settings.txt, one "name=value" a line; lines it does
// not know are left out. The map's options stay in BotW Unexplored's settings.txt, which the app on its own still uses:
// with a newer version of that file it would read none of them and stop saving them.
namespace CompanionSettings
{
    constexpr int Sections = 6; // the map, Dishes, Armor (0.2.3; before the Reserve since 0.2.9), Reserve, Sell, EXP

    // The section the app was closed on; the map (0) when it is not there or not known.
    int ReadSection(std::istream& input);
    bool WriteSection(std::ostream& output, int section);
}
