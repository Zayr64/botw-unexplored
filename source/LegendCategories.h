#pragma once

#include <cstddef>

namespace LegendCategories
{
    enum ButtonTypes
    {
        Koroks = 0,
        Shrines,
        Hinoxes,
        Taluses,
        Moldugas,
        Locations,      // the named places not visited yet, the third part of the map completion
        RareChests,     // the special chests; on the map each of their three groups has its icon (Chests.h)
        Walls,
        Quests,   // where the side and shrine quests not taken yet are given (QuestMap.h)
        Towers,       // the towers not activated yet (LocationState.h)
        GreatFairies, // the fountains whose Great Fairy still sleeps
        HeroPath, // not objects: the line of where Link has walked (HeroPath.h)
        EnemyCamps, // the camps whose chest, unlocked once all their enemies are defeated, is still closed
        Lynels,     // those not defeated since the last Blood Moon (Lynels.h)
        ActiveQuests, // where the quests in progress (main ones too) lead now; part of Quests up to Companion 0.2.4
        Count
    };

    constexpr size_t ButtonCount = static_cast<size_t>(ButtonTypes::Count);
}
