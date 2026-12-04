#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "SaveParser.h"

namespace
{
    std::vector<uint8_t> ReadAll(const std::string& path)
    {
        std::vector<uint8_t> bytes;
        FILE* file = std::fopen(path.c_str(), "rb");
        if (file == nullptr)
            return bytes;
        uint8_t buffer[65536];
        size_t n;
        while ((n = std::fread(buffer, 1, sizeof(buffer), file)) > 0)
            bytes.insert(bytes.end(), buffer, buffer + n);
        std::fclose(file);
        return bytes;
    }

    void AppendU32(std::vector<uint8_t>& buffer, uint32_t value)
    {
        buffer.push_back(static_cast<uint8_t>(value));
        buffer.push_back(static_cast<uint8_t>(value >> 8));
        buffer.push_back(static_cast<uint8_t>(value >> 16));
        buffer.push_back(static_cast<uint8_t>(value >> 24));
    }

    void AppendRecord(std::vector<uint8_t>& buffer, uint32_t hash, uint32_t value)
    {
        AppendU32(buffer, hash);
        AppendU32(buffer, value);
    }

    std::vector<uint8_t> MakeValidBuffer(bool includeDlc)
    {
        std::vector<uint8_t> buffer(SaveParser::HeaderSize, 0);
        AppendRecord(buffer, SaveParser::PlaytimeHash, 12345);
        if (includeDlc)
            AppendRecord(buffer, SaveParser::BalladOfHeroesReadyHash, 1);
        const size_t targetRecordCount = SaveParser::MinimumRecordCount;
        for (size_t index = includeDlc ? 2 : 1; index < targetRecordCount; ++index)
            AppendRecord(buffer, 0x10000000u + static_cast<uint32_t>(index), static_cast<uint32_t>(index));
        return buffer;
    }
}

int main()
{
    SaveParser::ParsedSaveState parsed;
    const std::vector<uint8_t> representative = MakeValidBuffer(true);
    assert(SaveParser::ParseSaveBuffer(representative.data(), representative.size(), parsed));
    assert(parsed.playtime == 12345);
    assert(parsed.hasDLC);
    assert(parsed.records.size() == SaveParser::MinimumRecordCount);
    assert(!parsed.hasPlayerPosition);

    {
        // x=-968, height=188, z=1621 (Great Plateau), as in a real save.
        std::vector<uint8_t> withPosition = MakeValidBuffer(false);
        const float position[3] = {-968.0f, 188.5f, 1621.25f};
        for (float component : position)
        {
            uint32_t bits;
            std::memcpy(&bits, &component, sizeof(bits));
            AppendRecord(withPosition, SaveParser::PlayerSavePosHash, bits);
        }
        SaveParser::ParsedSaveState positioned;
        assert(SaveParser::ParseSaveBuffer(withPosition.data(), withPosition.size(), positioned));
        assert(positioned.hasPlayerPosition);
        assert(positioned.playerPosition[0] == -968.0f);
        assert(positioned.playerPosition[1] == 188.5f);
        assert(positioned.playerPosition[2] == 1621.25f);

        // A position outside the map is ignored.
        std::vector<uint8_t> outside = MakeValidBuffer(false);
        const float far[3] = {90000.0f, 0.0f, 0.0f};
        for (float component : far)
        {
            uint32_t bits;
            std::memcpy(&bits, &component, sizeof(bits));
            AppendRecord(outside, SaveParser::PlayerSavePosHash, bits);
        }
        SaveParser::ParsedSaveState farState;
        assert(SaveParser::ParseSaveBuffer(outside.data(), outside.size(), farState));
        assert(!farState.hasPlayerPosition);
    }

    std::vector<uint8_t> representativeWithTrailer = representative;
    AppendU32(representativeWithTrailer, SaveParser::Trailer);
    assert(SaveParser::ParseSaveBuffer(representativeWithTrailer.data(), representativeWithTrailer.size(), parsed));
    assert(parsed.playtime == 12345);
    assert(parsed.records.size() == SaveParser::MinimumRecordCount);
    // Four bytes that are not the trailer: half a record, where a copy cut short at a cluster of the card ends.
    std::vector<uint8_t> cutInARecord = representative;
    AppendU32(cutInARecord, 0x7fc0ffee);
    assert(!SaveParser::ParseSaveBuffer(cutInARecord.data(), cutInARecord.size(), parsed));

    {
        // caption.sav: the save time is found by its hash, wherever its record is.
        std::vector<uint8_t> caption(SaveParser::HeaderSize, 0);
        AppendRecord(caption, 0x10b14096u, 1);
        AppendRecord(caption, SaveParser::SaveTimeHash, 1795536672u); // 2026-11-26 15:52:43 (local, written as UTC)
        AppendU32(caption, SaveParser::Trailer);
        assert(SaveParser::CaptionTime(caption.data(), caption.size()) == 1795536672u);
        assert(SaveParser::CaptionTime(caption.data(), caption.size() - 8) == 0); // cut before it
        std::vector<uint8_t> tooOld(SaveParser::HeaderSize, 0);
        AppendRecord(tooOld, SaveParser::SaveTimeHash, 1000u); // 1970: not a save time
        assert(SaveParser::CaptionTime(tooOld.data(), tooOld.size()) == 0);
        assert(SaveParser::CaptionTime(nullptr, 0) == 0);
    }

    if (const char* folder = std::getenv("SAVE_FOLDER"))
    {
        // A real save (never in the repository): every slot whole, its caption.sav with a time.
        for (int slot = 0; slot <= 5; ++slot)
        {
            const std::string dir = std::string(folder) + "/" + std::to_string(slot);
            const std::vector<uint8_t> save = ReadAll(dir + "/game_data.sav");
            const std::vector<uint8_t> caption = ReadAll(dir + "/caption.sav");
            SaveParser::ParsedSaveState whole;
            assert(SaveParser::ParseSaveBuffer(save.data(), save.size(), whole));
            assert(SaveParser::CaptionTime(caption.data(), caption.size()) != 0);
            if (slot != 0)
                continue;
            // Cut at each cluster of 32 KB (the SD card's; where a copy stops when the card fills or the console goes
            // off): 17 of the 31 cuts passed until 0.2.11, none passes now.
            int cuts = 0;
            for (size_t size = 32768; size < save.size(); size += 32768, ++cuts)
            {
                SaveParser::ParsedSaveState cut;
                assert(!SaveParser::ParseSaveBuffer(save.data(), size, cut));
            }
            std::printf("%s: 6 slots whole, %d cuts refused\n", folder, cuts);
        }
    }
    if (const char* path = std::getenv("CUT_SAVE"))
    {
        // A copy cut short, as one left on the card (never in the repository).
        const std::vector<uint8_t> save = ReadAll(path);
        SaveParser::ParsedSaveState cut;
        if (!save.empty())
        {
            assert(!SaveParser::ParseSaveBuffer(save.data(), save.size(), cut));
            std::printf("%s (%zu bytes): refused\n", path, save.size());
        }
    }

    std::vector<uint8_t> random(SaveParser::HeaderSize + SaveParser::RecordSize * SaveParser::MinimumRecordCount, 0xa5);
    assert(!SaveParser::ParseSaveBuffer(random.data(), random.size(), parsed));

    assert(!SaveParser::ParseSaveBuffer(nullptr, 0, parsed));

    std::vector<uint8_t> playtimeOnly(SaveParser::HeaderSize, 0);
    AppendRecord(playtimeOnly, SaveParser::PlaytimeHash, 1);
    assert(playtimeOnly.size() == 20);
    assert(!SaveParser::ParseSaveBuffer(playtimeOnly.data(), playtimeOnly.size(), parsed));

    std::vector<uint8_t> truncatedAfterPlaytime = MakeValidBuffer(false);
    truncatedAfterPlaytime.resize(20);
    assert(!SaveParser::ParseSaveBuffer(truncatedAfterPlaytime.data(), truncatedAfterPlaytime.size(), parsed));

    std::vector<uint8_t> truncatedMiddleRecord = MakeValidBuffer(false);
    truncatedMiddleRecord.resize(truncatedMiddleRecord.size() - 5);
    assert(!SaveParser::ParseSaveBuffer(truncatedMiddleRecord.data(), truncatedMiddleRecord.size(), parsed));

    std::vector<uint8_t> malformedAlignment = MakeValidBuffer(false);
    malformedAlignment.push_back(0);
    assert(!SaveParser::ParseSaveBuffer(malformedAlignment.data(), malformedAlignment.size(), parsed));

    std::vector<uint8_t> anomalousTrailer = MakeValidBuffer(false);
    anomalousTrailer.push_back(0);
    anomalousTrailer.push_back(0);
    assert(!SaveParser::ParseSaveBuffer(anomalousTrailer.data(), anomalousTrailer.size(), parsed));

    const std::vector<uint8_t> unknownHashes = MakeValidBuffer(false);
    assert(SaveParser::ParseSaveBuffer(unknownHashes.data(), unknownHashes.size(), parsed));
    assert(!parsed.hasDLC);

    SaveParser::ParsedSaveState previousState;
    assert(SaveParser::ParseSaveBuffer(representative.data(), representative.size(), previousState));
    const SaveParser::ParsedSaveState expectedState = previousState;
    assert(!SaveParser::ParseSaveBuffer(malformedAlignment.data(), malformedAlignment.size(), previousState));
    assert(previousState.playtime == expectedState.playtime);
    assert(previousState.hasDLC == expectedState.hasDLC);
    assert(previousState.records.size() == expectedState.records.size());
    assert(std::equal(previousState.records.begin(), previousState.records.end(), expectedState.records.begin(),
        [](const SaveParser::Record& left, const SaveParser::Record& right)
        {
            return left.hash == right.hash && left.value == right.value;
        }));
}
