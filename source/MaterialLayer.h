#pragma once

#ifdef BOTW_COMPANION
#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec2.hpp>

// The places of one material over the map (0.2.15, A on a material of the Reserve). While it shows, the map's own icons
// are out of the way: B brings them back.
namespace MaterialLayer
{
    struct Material
    {
        uint32_t item = 0;
        std::string name;
        std::string amount;  // "7/94", as in the Reserve
        std::string picture; // the path of its icon
    };

    // `from`: where the nearest places are counted from (Link, or the middle of the map shown), in map units. False when
    // the material has no place.
    bool Show(const Material& material, const glm::vec2& from);
    // The areas that have the most of these materials together (0.2.16, Y on the Reserve; MaterialAreas.h), one at a time.
    // False when none of them has a place of its own.
    bool ShowAreas(const std::vector<Material>& materials, const glm::vec2& from);
    bool ShowsAreas();
    // Finds the nearest place of the source shown, once the map's zoom is the one to show it at.
    void Locate();
    void Close();
    bool Active();

    int SourceCount();
    void StepSource(int step); // the next or previous source: deposits, taluses, shops...

    bool HasStops();         // marks to go through one by one (a route or a region is seen as a whole), or areas
    void StepStop(int step); // the next nearest, or the next area, around
    // Where the map should look now, and at what zoom: from the one it has, one that shows the place and what is around
    // it, the whole route or region, or the whole area.
    glm::vec2 Target();
    float ZoomFor(float current);

    void Render();     // the places, over the map
    void RenderPanel(); // the material and the source, at the top left
    void Destroy();
}
#endif
