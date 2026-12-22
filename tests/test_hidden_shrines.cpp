// The shrines that are not simply there: a table of its own, against the app's shrines.
// QUESTS_FILE: a real quests.txt (never in the repository), to check that the quest of each is in it.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

#include "HiddenShrines.h"
#include "QuestMap.h"
#include "ShrineFlags.h"

using namespace Data;

int main()
{
    std::set<uint32_t> shrines;
    for (int i = 0; i < 136; ++i)
    {
        char name[32];
        snprintf(name, sizeof(name), "Location_Dungeon%03d", i);
        shrines.insert(ShrineFlags::Crc32(name));
    }
    int how[4] = {};
    std::set<uint32_t> flags;
    for (int i = 0; i < HiddenShrinesCount; ++i)
    {
        const HiddenShrine& shrine = HiddenShrines[i];
        assert(shrines.count(shrine.hash) == 1);
        assert(i == 0 || HiddenShrines[i - 1].hash < shrine.hash);
        assert(FindHiddenShrine(shrine.hash) == &shrine);
        assert((shrine.quest != 0) == (shrine.how == HiddenHow::Quest));
        assert((shrine.flag == 0) == (shrine.how == HiddenHow::Ice));
        if (shrine.flag != 0)
            assert(flags.insert(shrine.flag).second);
        ++how[static_cast<int>(shrine.how)];
    }
    assert(how[0] == 44 && how[1] == 2 && how[2] == 1 && how[3] == 2 && FindHiddenShrine(0) == nullptr);

    int named = 0;
    if (const char* path = std::getenv("QUESTS_FILE"))
    {
        assert(QuestMap::Load(path));
        for (int i = 0; i < HiddenShrinesCount; ++i)
            for (const QuestMap::Entry& entry : QuestMap::Entries())
                if (HiddenShrines[i].quest != 0 && entry.startHash == HiddenShrines[i].quest)
                {
                    ++named;
                    assert(!entry.name.empty() && (entry.shrine || entry.main || !entry.name.empty()));
                }
        assert(named == 44);
    }
    printf("hidden shrines: ok (%d, %d with the quest's name)\n", HiddenShrinesCount, named);
    return 0;
}
