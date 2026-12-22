// The places of the enemies EXP counts: a table of its own, against the app's shrines and the game's rule for the types.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>

#include "EnemyPlaces.h"
#include "Lynels.h"
#include "ShrineFlags.h"

using namespace Data;

namespace
{
    // What counts for an enemy at this level
    std::map<std::string, int> CountAt(float level)
    {
        std::map<std::string, int> count;
        for (int i = 0; i < EnemyPlacesCount; ++i)
            ++count[EnemyKinds[EnemyKindAt(EnemyPlaces[i], level)].counter];
        return count;
    }
}

int main()
{
    std::set<uint32_t> shrines;
    for (int i = 0; i < 136; ++i)
    {
        char name[32];
        snprintf(name, sizeof(name), "Location_Dungeon%03d", i);
        shrines.insert(ShrineFlags::Crc32(name));
    }
    std::set<uint32_t> counters;
    for (int i = 0; i < KillPointsCount; ++i)
        counters.insert(KillPointsTable[i].flag);

    std::set<int> last; // the kinds nothing takes the place of
    for (int i = 0; i < EnemyKindsCount; ++i)
    {
        const EnemyKind& kind = EnemyKinds[i];
        assert(kind.next == -1 || (kind.next == i + 1 && kind.next < EnemyKindsCount));
        if (kind.next >= 0)
            continue;
        last.insert(i);
        // EXP counts every one that does not become another
        assert(counters.count(ShrineFlags::Crc32((std::string("Defeated_") + kind.counter + "_Num").c_str())) == 1);
    }
    int inShrines = 0;
    for (int i = 0; i < EnemyPlacesCount; ++i)
    {
        const EnemyPlace& place = EnemyPlaces[i];
        assert(i == 0 || EnemyPlaces[i - 1].hash < place.hash);
        assert(place.kind < EnemyKindsCount);
        assert(place.from == 0 || place.from != place.until);
        assert(!place.scales || last.count(place.kind) == 0 || EnemyKinds[place.kind].next == -1);
        if (place.shrine != 0)
        {
            ++inShrines;
            assert(shrines.count(place.shrine) == 1 && place.x == 0.0f && place.z == 0.0f && !place.scales);
        }
        else
            assert(place.x > -5000.0f && place.x < 5000.0f && place.z > -4000.0f && place.z < 4000.0f &&
                   (place.x != 0.0f || place.z != 0.0f));
    }
    assert(inShrines == 17);

    // The type goes up while the level is above the number of the type, never down, and only where the map says so
    EnemyPlace place = {1, 1.0f, 1.0f, 0, true, 0, 0, 0};
    const auto at = [&](float level) { return std::string(EnemyKinds[EnemyKindAt(place, level)].counter); };
    assert(at(4.0f) == "Enemy_Bokoblin_Junior" && at(4.1f) == "Enemy_Bokoblin_Middle");
    assert(at(32.0f) == "Enemy_Bokoblin_Senior" && at(32.1f) == "Enemy_Bokoblin_Dark" && at(500.0f) == "Enemy_Bokoblin_Dark");
    place.kind = 2;
    assert(at(0.0f) == "Enemy_Bokoblin_Senior");
    place.scales = false;
    assert(at(500.0f) == "Enemy_Bokoblin_Senior");

    const std::map<std::string, int> low = CountAt(0.0f), high = CountAt(70.3f);
    assert(low.at("Enemy_Bokoblin_Senior") == 247 && low.count("Enemy_Bokoblin_Dark") == 0);
    assert(high.at("Enemy_Bokoblin_Senior") == 202 && high.at("Enemy_Bokoblin_Dark") == 113);
    assert(high.at("Enemy_Moriblin_Senior") == 109 && high.at("Enemy_Moriblin_Dark") == 52);
    assert(high.at("Enemy_Lizalfos_Senior") == 103 && high.at("Enemy_Lizalfos_Dark") == 93);
    // As many as the legend has: 40 Hinox and Stalnox, 40 Taluses and 4 Moldugas; and the Titan of the Expansion Pass
    int giants = 0, golems = 0;
    for (const auto& entry : high)
    {
        giants += entry.first.compare(0, 12, "Enemy_Giant_") == 0 ? entry.second : 0;
        golems += entry.first.compare(0, 12, "Enemy_Golem_") == 0 ? entry.second : 0;
    }
    assert(giants == 40 && golems == 41 && high.at("Enemy_Sandworm") == 4);
    // The two bosses of the Expansion Pass: one place each, made by the flag of its quest and never removed
    const auto boss = [&](const char* counter, const char* flag) {
        int found = 0;
        for (int i = 0; i < EnemyPlacesCount; ++i)
            if (std::string(EnemyKinds[EnemyPlaces[i].kind].counter) == counter)
            {
                ++found;
                assert(EnemyPlaces[i].from == ShrineFlags::Crc32(flag) && EnemyPlaces[i].until == 0 && !EnemyPlaces[i].scales);
            }
        return found;
    };
    assert(boss("Enemy_Golem_Fire_R", "BalladOfHeroGoron_Activated") == 1);
    assert(boss("Enemy_SandwormR", "BalladOfHeroGerudo_Activated") == 1);
    assert(high.at("RemainsFire_Drone_A_01") == 18);
    printf("%d enemies, %d in shrines\n", EnemyPlacesCount, inShrines);
}
