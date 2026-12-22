#pragma once

#include <cstdint>

// The enemies of the map that the world's level counts, for EXP to show where they are (EnemyPlacesData.cpp, generated
// by tools/gen_enemy_places.py). The Lynels are in Lynels.h.
namespace Data
{
    struct EnemyKind
    {
        const char* counter; // the actor its kills count for
        int8_t next;         // the kind that takes its place while the enemy level is above `until`; -1 for none
        float until;
        int8_t above;        // the kind Master Mode puts in its place, once the level is taken into account; -1 for none
    };
    extern const EnemyKind EnemyKinds[];
    extern const int EnemyKindsCount;

    struct EnemyPlace
    {
        uint32_t hash;   // CRC32 of its flag: set when defeated, reset by the Blood Moon
        float x;
        float z;
        uint8_t kind;    // in EnemyKinds, as the map places it
        bool scales;     // becomes a stronger kind as the world's level rises
        uint32_t from;   // CRC32 of the flag that makes it, or 0
        uint32_t until;  // CRC32 of the flag that removes it, or 0
        uint32_t shrine; // the location hash of the shrine it is in, like Data::Shrine, or 0; then x and z are 0
        bool ranksUp;    // Master Mode puts the kind above it in its place
        bool masterMode; // only there in Master Mode
    };
    extern const EnemyPlace EnemyPlaces[]; // sorted by hash
    extern const int EnemyPlacesCount;

    // The kind of an enemy at this enemy level, as ksys::eco::LevelSensor::scaleActor picks it and, in Master Mode, as
    // uking::aoc::HardModeManager::rankUpEnemy changes it after that (zeldaret/botw).
    inline int EnemyKindAt(const EnemyPlace& place, float enemyLevel, bool masterMode)
    {
        int kind = place.kind;
        while (place.scales && EnemyKinds[kind].next >= 0 && enemyLevel > EnemyKinds[kind].until)
            kind = EnemyKinds[kind].next;
        return masterMode && place.ranksUp && EnemyKinds[kind].above >= 0 ? EnemyKinds[kind].above : kind;
    }
}
