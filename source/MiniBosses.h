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
    std::string WhyNone(const std::string& actor); // what to say of one without a place now
}
#endif
