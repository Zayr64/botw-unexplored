#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "SaveLoadDecision.h"
#include "SaveParser.h"

namespace
{
    using SaveLoadDecision::SlotCandidate;
    using SaveLoadDecision::SlotRule;

    // slot -> {save time, playtime}; a slot not in the map has no game_data.sav. Which slots were read is counted.
    struct Slots
    {
        std::map<int, std::pair<uint32_t, uint32_t>> saves;
        std::vector<int> read;
        SlotRule rule = SlotRule::None;

        int Pick()
        {
            std::vector<SlotCandidate> slots;
            for (const auto& save : saves)
            {
                SlotCandidate candidate;
                candidate.slot = save.first;
                candidate.timestamp = save.second.first;
                slots.push_back(candidate);
            }
            read.clear();
            return SaveLoadDecision::PickMostRecentSlot(slots, [this](int slot)
            {
                read.push_back(slot);
                return saves[slot].second;
            }, &rule);
        }
    };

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
}

int main()
{
    {
        Slots s;
        // Like a real save: autosave slots a few minutes apart, slot 0 the newest; only its game_data.sav is read.
        s.saves = {{0, {1793017603u, 11700}}, {1, {1793017012u, 11100}}, {5, {1793017570u, 11690}}};
        assert(s.Pick() == 0 && s.rule == SlotRule::ByDate && s.read == std::vector<int>({0}));
        // An older save was loaded: slot 2 is newer by time, slot 4 still has more playtime.
        s.saves = {{2, {2000u, 9000}}, {4, {1000u, 12000}}};
        assert(s.Pick() == 2 && s.rule == SlotRule::ByDate);
        // A slot without a time (an old copy) does not make the playtime decide for every slot (until 0.2.11 it did:
        // slot 4 won).
        s.saves = {{2, {2000u, 9000}}, {4, {0u, 12000}}};
        assert(s.Pick() == 2 && s.rule == SlotRule::ByDate && s.read == std::vector<int>({2}));
        // The copies on the SD card on 03/12: 0/ with a date, 1/ and 3/ from before zayr8, without one.
        s.saves = {{0, {1795536672u, 182334}}, {1, {0u, 182100}}, {3, {0u, 182593}}};
        assert(s.Pick() == 0 && s.rule == SlotRule::ByDate);
        // The newest is not a save (cut short, corrupted): the next one by date.
        s.saves = {{0, {3000u, 0}}, {1, {2000u, 500}}, {2, {1000u, 600}}};
        assert(s.Pick() == 1 && s.read == std::vector<int>({0, 1}));
        // The same time: the playtime breaks the tie; the same playtime too: the higher slot.
        s.saves = {{1, {2000u, 500}}, {2, {2000u, 400}}, {3, {1000u, 900}}};
        assert(s.Pick() == 1);
        s.saves = {{1, {2000u, 500}}, {2, {2000u, 500}}};
        assert(s.Pick() == 2);
        // No time anywhere: the playtime (the higher slot on a tie).
        s.saves = {{1, {0u, 100}}, {3, {0u, 200}}, {4, {0u, 200}}};
        assert(s.Pick() == 4 && s.rule == SlotRule::ByPlaytime);
        // No dated slot is a save: the undated ones by playtime.
        s.saves = {{0, {3000u, 0}}, {2, {0u, 50}}};
        assert(s.Pick() == 2 && s.rule == SlotRule::ByPlaytime);
        // A caption.sav without its game_data.sav, and no save at all.
        s.saves = {{0, {3000u, 0}}};
        assert(s.Pick() == -1 && s.rule == SlotRule::None);
        s.saves.clear();
        assert(s.Pick() == -1 && s.rule == SlotRule::None);
    }
    if (const char* folder = std::getenv("SAVE_FOLDER"))
    {
        // A real save (slots 0 to 5, never in the repository): the pick by the dates of its caption.sav files.
        std::vector<SlotCandidate> slots;
        for (int slot = 0; slot <= 5; ++slot)
        {
            const std::vector<uint8_t> caption = ReadAll(std::string(folder) + "/" + std::to_string(slot) + "/caption.sav");
            SlotCandidate candidate;
            candidate.slot = slot;
            candidate.timestamp = SaveParser::CaptionTime(caption.data(), caption.size());
            slots.push_back(candidate);
        }
        int reads = 0;
        SlotRule rule = SlotRule::None;
        const int picked = SaveLoadDecision::PickMostRecentSlot(slots, [&](int slot)
        {
            ++reads;
            const std::vector<uint8_t> save = ReadAll(std::string(folder) + "/" + std::to_string(slot) + "/game_data.sav");
            SaveParser::ParsedSaveState parsed;
            return SaveParser::ParseSaveBuffer(save.data(), save.size(), parsed) ? parsed.playtime : 0u;
        }, &rule);
        assert(picked >= 0 && rule == SlotRule::ByDate && reads == 1);
        for (const SlotCandidate& candidate : slots)
            assert(candidate.timestamp != 0 && candidate.timestamp <= slots[picked].timestamp);
        std::printf("%s: slot %d by date, %d game_data.sav read of 6\n", folder, picked, reads);
    }
    using SaveLoadDecision::Resolve;
    using SaveLoadDecision::MountStatus;
    assert(Resolve(MountStatus::Success, false, true).success);
    assert(!Resolve(MountStatus::Success, false, false).success);
    assert(Resolve(MountStatus::SaveInaccessible, false, true).success);
    assert(Resolve(MountStatus::SaveInaccessible, false, true).loadedSavefile);
    assert(!Resolve(MountStatus::SaveInaccessible, false, true).masterModeLoaded);
    assert(Resolve(MountStatus::SaveInaccessible, true, true).success);
    assert(Resolve(MountStatus::SaveInaccessible, true, true).masterModeLoaded);
    assert(!Resolve(MountStatus::SaveInaccessible, false, false).success);
    assert(Resolve(MountStatus::SaveInaccessible, false, false).showGameRunningDialog);
    assert(!Resolve(MountStatus::NotSelected, false, true).success);
    assert(!Resolve(MountStatus::NoSave, false, true).success);
    assert(!Resolve(MountStatus::AccountError, false, true).success);
    assert(SaveLoadDecision::ResolveProfilePicker(true, true) == SaveLoadDecision::ProfilePickerStatus::Selected);
    assert(SaveLoadDecision::ResolveProfilePicker(true, false) == SaveLoadDecision::ProfilePickerStatus::NotSelected);
    assert(SaveLoadDecision::ResolveProfilePicker(false, true) == SaveLoadDecision::ProfilePickerStatus::Error);
    assert(static_cast<int>(MountStatus::NotSelected) != static_cast<int>(MountStatus::NoSave));
}
