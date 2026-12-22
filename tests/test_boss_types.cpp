#include <cassert>
#include <cstdio>

#include "BossTypes.h"

// Every Hinox and Talus has one type; tests/test_data_mapping.py and the generator check the hashes against Data.cpp.
int main()
{
    using Data::BossType;
    int count[static_cast<int>(BossType::Count)] = {};
    for (int i = 0; i < Data::BossTypesCount; ++i)
    {
        const Data::BossTypeEntry& entry = Data::BossTypes[i];
        assert(i == 0 || Data::BossTypes[i - 1].hash < entry.hash);
        assert(entry.type < BossType::Count && Data::FindBossType(entry.hash, false) == entry.type);
        ++count[static_cast<int>(entry.type)];
    }
    const int expected[] = {7, 16, 7, 9, 1, 11, 12, 7, 5, 5};
    for (int i = 0; i < static_cast<int>(BossType::Count); ++i)
        assert(count[i] == expected[i]);
    assert(Data::BossTypesCount == 80); // 40 and 40
    assert(Data::FindBossType(0, false) == BossType::Count && Data::FindBossType(0, true) == BossType::Count);
    // Master Mode: one type up, but for the four that keep theirs. As many as in the places of EXP (test_enemy_places)
    int master[static_cast<int>(BossType::Count)] = {};
    for (int i = 0; i < Data::BossTypesCount; ++i)
        ++master[static_cast<int>(Data::FindBossType(Data::BossTypes[i].hash, true))];
    const int inMaster[] = {1, 7, 22, 9, 1, 1, 10, 19, 5, 5};
    for (int i = 0; i < static_cast<int>(BossType::Count); ++i)
        assert(master[i] == inMaster[i]);

    std::printf("boss types: ok\n");
    return 0;
}
