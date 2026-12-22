#pragma once

#ifdef BOTW_COMPANION
#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec2.hpp>

#include "ObjectTypes.h"

// Where the mini-bosses of the EXP tab are (0.2.17): for each enemy that tab counts, the ones of its type on the map the
// player has never defeated. The Lynels have no such mark: the ones there now, not defeated since the last Blood Moon.
namespace MiniBosses
{
    struct Place
    {
        glm::vec2 at; // on the map
        Data::ObjectType type;
        uint32_t hash;
    };

    bool IsLynel(const std::string& actor);
    int Count(const std::string& actor); // 0 for an enemy without places of its own
    std::vector<Place> Places(const std::string& actor);
}
#endif
