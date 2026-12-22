#pragma once

#include <cstdint>
#include <vector>

#include "MaterialPlaces.h"

// The areas of the map that have the most of the missing materials together (0.2.16, Y on the Reserve): few circles that
// between them have every material with a place of its own.
namespace Data
{
    constexpr float AreaRadius = 500.0f; // metres
    constexpr int AreaEnoughPlaces = 3;  // an area has a material from this many places on (or from all there are at most)

    struct AreaMaterial
    {
        int index;  // in the materials asked for
        int places; // of it inside the area
    };
    struct MaterialArea
    {
        PlacePoint center;
        std::vector<AreaMaterial> materials; // in the order asked for
        int newOnes; // how many of them no area before this one has
    };

    // Whether a source counts for the areas: places of its own. Not a dragon's way, not a region where the game makes a
    // creature around the player, not a shop.
    bool CountsForAreas(const PlaceGroup& group);
    // The places of a material that count, inside a circle.
    std::vector<PlacePoint> PlacesInArea(uint32_t item, const PlacePoint& center, float radius, bool masterMode);

    // Each area is the one with the most materials that the areas before it have not (then with the most materials, then
    // with the most places), until none is left out. `covered`: how many of the materials have an area.
    std::vector<MaterialArea> BestAreas(const std::vector<uint32_t>& items, int& covered, bool masterMode);
}
