#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace SaveParser
{
    constexpr uint32_t PlaytimeHash = 0x73c29681;
    constexpr uint32_t BalladOfHeroesReadyHash = 1186840637;
    // PlayerSavePos: x, height and z of the last save, stored as three records with the same hash.
    constexpr uint32_t PlayerSavePosHash = 0xa40ba103;
    constexpr size_t HeaderSize = 0x0c;
    constexpr size_t RecordSize = 8;
    constexpr size_t MinimumRecordCount = 32;
    constexpr size_t SupportedTrailingDataSize = 4;
    // What those four bytes are in a whole file (game_data.sav and caption.sav). A copy cut short at a cluster of the
    // SD card (a multiple of 4 KB) ends with half a record instead: four bytes of a hash.
    constexpr uint32_t Trailer = 0xffffffff;
    // caption.sav has records like game_data.sav; this one is the time of the save (seconds since 1970, the console's
    // local time written as if it were UTC).
    constexpr uint32_t SaveTimeHash = 0x0ba7cf40;

    struct Record
    {
        uint32_t hash = 0;
        uint32_t value = 0;
    };

    struct ParsedSaveState
    {
        uint32_t playtime = 0;
        bool hasDLC = false;
        bool hasPlayerPosition = false;
        float playerPosition[3] = {0.0f, 0.0f, 0.0f};
        std::vector<Record> records;
    };

    bool ParseSaveBuffer(const uint8_t* data, size_t size, ParsedSaveState& result);

    // The time of the save kept in a caption.sav (its SaveTimeHash record, wherever it is), 0 when there is none or it
    // is not between 2017 and 2100.
    uint32_t CaptionTime(const uint8_t* data, size_t size);

    // Whether x, height and z can be a place on the world map (not zeros, not far outside of it).
    bool IsPlausiblePosition(const float position[3]);
}
