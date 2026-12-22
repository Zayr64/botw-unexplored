#pragma once

#ifdef BOTW_COMPANION
#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec2.hpp>

#include "ObjectTypes.h"

// Where the enemies of the EXP tab are (0.2.17, all of them since 0.2.18). Of a Hinox, a Talus or a Molduga, the ones of
// its type the player has never defeated and, when none is left, the ones there now, as of every other enemy: not
// defeated since the last Blood Moon, of the type the world's level makes them.
namespace MiniBosses
{
    struct Place
    {
        glm::vec2 at; // on the map
        Data::ObjectType type; // of a mini-boss
        uint32_t hash;         // of a mini-boss: 0 for the others
        std::string shrine;    // the name of the shrine it is in
    };

    bool IsMiniBoss(const std::string& actor); // Hinox, Talus and Molduga
    bool Has(const std::string& actor);        // whether it has a place now
    // `never`: whether these are the ones never defeated
    std::vector<Place> Places(const std::string& actor, bool& never);
    // What to say of one without a place now, defeated `kills` times
    std::string WhyNone(const std::string& actor, int kills);

    // Whether an enemy of EXP can be fought now, and if not what it waits for (0.2.19)
    enum class Status
    {
        Now,       // it has a place, or comes to Link on the road
        BloodMoon, // all of them defeated until it
        Quest,     // a quest, or the story, brings it
        Level,     // the enemy level has not come to its type
        Gone       // its quest is over, or stronger types took the place of its own
    };
    // `level`: with Status::Level, the enemy level it comes after
    Status StatusOf(const std::string& actor, float& level);
}
#endif
