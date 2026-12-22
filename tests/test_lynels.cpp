// The Lynels: which ones are there, and the type each one is at a level (tools/gen_lynels.py).
#include <cassert>
#include <set>

#include "Lynels.h"
#include "ShrineFlags.h"

using Data::Lynel;
using Data::LynelType;

namespace
{
    // How many there are with these flags set, as Map::UpdateMapObjects tells.
    int CountThere(const std::set<uint32_t>& flags, bool masterMode)
    {
        int count = 0;
        for (int i = 0; i < Data::LynelsCount; ++i)
        {
            const Lynel& lynel = Data::Lynels[i];
            count += !((lynel.masterMode && !masterMode) || (lynel.from != 0 && flags.count(lynel.from) == 0) ||
                       (lynel.until != 0 && flags.count(lynel.until) == 1));
        }
        return count;
    }
}

int main()
{
    assert(Data::LynelsCount == 27);
    int scaled = 0, masterMode = 0;
    for (int i = 0; i < Data::LynelsCount; ++i)
    {
        const Lynel& lynel = Data::Lynels[i];
        assert(i == 0 || Data::Lynels[i - 1].hash < lynel.hash);
        assert(Data::FindLynel(lynel.hash) == &lynel);
        scaled += lynel.scales;
        masterMode += lynel.masterMode;
        // Those that are not always there keep their type
        assert(!lynel.scales || (lynel.from == 0 && lynel.until == 0 && !lynel.masterMode));
    }
    assert(scaled == 18 && masterMode == 1);
    assert(Data::FindLynel(0) == nullptr);

    // 22 at any time, 23 in Master Mode: one of the four of the arena and one of the two of the mountain
    const uint32_t mountain = ShrineFlags::Crc32("Water_Relic_Step1_1");
    for (const char* name : {"BattleArena_Level1", "BattleArena_Level2", "BattleArena_Level3", "BattleArena_Level4"})
    {
        const uint32_t arena = ShrineFlags::Crc32(name);
        assert(CountThere({arena}, false) == 22);
        assert(CountThere({arena, mountain}, false) == 22);
        assert(CountThere({arena, mountain}, true) == 23);
    }

    // The type only goes up, while the level is above the number of the type (not when it is equal)
    Lynel lynel = {1u, 0.0f, 0.0f, LynelType::Red, true, false, 0u, 0u, true};
    assert(Data::LynelTypeAt(lynel, 0.0f, false) == LynelType::Red);
    assert(Data::LynelTypeAt(lynel, 39.0f, false) == LynelType::Red);
    assert(Data::LynelTypeAt(lynel, 39.1f, false) == LynelType::Blue);
    assert(Data::LynelTypeAt(lynel, 56.0f, false) == LynelType::Blue);
    assert(Data::LynelTypeAt(lynel, 70.0f, false) == LynelType::White);
    assert(Data::LynelTypeAt(lynel, 84.0f, false) == LynelType::White);
    assert(Data::LynelTypeAt(lynel, 84.1f, false) == LynelType::Silver);
    lynel.type = LynelType::Blue;
    assert(Data::LynelTypeAt(lynel, 45.0f, false) == LynelType::Blue);
    assert(Data::LynelTypeAt(lynel, 70.0f, false) == LynelType::White);
    lynel.type = LynelType::White;
    assert(Data::LynelTypeAt(lynel, 10.0f, false) == LynelType::White);
    assert(Data::LynelTypeAt(lynel, 90.0f, false) == LynelType::Silver);
    lynel.type = LynelType::Silver;
    assert(Data::LynelTypeAt(lynel, 200.0f, false) == LynelType::Silver);
    lynel.type = LynelType::Red;
    lynel.scales = false;
    assert(Data::LynelTypeAt(lynel, 200.0f, false) == LynelType::Red);

    // Master Mode: one type up after the level, Gold the last; not the one only it has nor the two of the mountain
    lynel = {1u, 0.0f, 0.0f, LynelType::White, true, false, 0u, 0u, true};
    assert(Data::LynelTypeAt(lynel, 0.0f, true) == LynelType::Silver && Data::LynelTypeAt(lynel, 84.1f, true) == LynelType::Gold);
    lynel.type = LynelType::Silver;
    assert(Data::LynelTypeAt(lynel, 0.0f, true) == LynelType::Gold && Data::LynelTypeAt(lynel, 0.0f, false) == LynelType::Silver);
    int keep = 0;
    for (int i = 0; i < Data::LynelsCount; ++i)
    {
        const Lynel& each = Data::Lynels[i];
        assert(each.type != LynelType::Gold);
        keep += !each.ranksUp;
        assert(each.ranksUp || Data::LynelTypeAt(each, 100.0f, true) == each.type);
    }
    assert(keep == 3);

    // The 50 kill counters, with the points of each kill
    assert(Data::KillPointsCount == 50);
    std::set<uint32_t> counters;
    for (int i = 0; i < Data::KillPointsCount; ++i)
    {
        assert(Data::KillPointsTable[i].points > 0.0f && counters.insert(Data::KillPointsTable[i].flag).second);
        if (Data::KillPointsTable[i].flag == ShrineFlags::Crc32("Defeated_Enemy_Bokoblin_Senior_Num"))
            assert(Data::KillPointsTable[i].points == 15.0f);
    }
    assert(counters.count(ShrineFlags::Crc32("Defeated_Enemy_Bokoblin_Senior_Num")) == 1);
    assert(Data::EnemyLevelPerPoint == 0.014f);
    return 0;
}
