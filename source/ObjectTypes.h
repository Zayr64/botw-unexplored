#pragma once

namespace Data
{
    enum class ObjectType
    {
        Korok,
        Shrine,
        DLCShrine,
        Location,
        Hinox,
        Talus,
        Molduga,
        Chest,        // a treasure chest of the world map
        SpecialChest, // one with armor, a key item, or a weapon or material found in very few chests
        BreakableWall, // a wall of the world map that a bomb breaks open
        Quest,         // where a side or shrine quest is taken (QuestMap.h)
        Tower,         // a tower not activated yet (LocationState.h)
        GreatFairy,    // a fountain whose Great Fairy sleeps
        EnemyCamp,     // the chest of an enemy camp
        Lynel,         // not defeated since the last Blood Moon
        Count
    };
}
