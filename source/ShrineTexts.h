#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

// The BotW Companion's shrine texts (0.2.5): the name and the trial of each shrine, the 16 of the Champions' Ballad
// too (until then their cards had no name). They are the game's own, so they come from the SD card,
// sdmc:/switch/botw-companion/shrines.txt, made by tools/gen_shrine_texts.py; without the file the cards stay as they
// were.
namespace ShrineTexts
{
    struct Entry
    {
        std::string name;
        std::string trial; // may be empty
    };

    // A first line "# BOTW_COMPANION_SHRINES 1", then "<CRC32 of Location_Dungeon<NNN>>\t<name>\t<trial>" per line.
    // False, with nothing read, when it is not such a file; lines that do not read are skipped.
    bool Parse(const std::string& text, std::unordered_map<uint32_t, Entry>& entries);

    bool Load(const std::string& path);
    // The texts of the shrine whose discovery flag is this hash; nullptr when there are none.
    const Entry* Find(uint32_t hash);
}
