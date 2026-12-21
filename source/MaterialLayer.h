#pragma once

#ifdef BOTW_COMPANION
#include <cstdint>
#include <string>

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
    // Finds the nearest place of the source shown, once the map's zoom is the one to show it at.
    void Locate();
    void Close();
    bool Active();

    int SourceCount();
    void StepSource(int step); // the next or previous source: deposits, taluses, shops...

    bool HasStops();         // marks to go through one by one (a route or a region is seen as a whole)
    void StepStop(int step); // the next nearest, around
    // Where the map should look now, and the largest zoom that still shows a route or a region (0 for places).
    glm::vec2 Target();
    float LargestZoom();

    void Render();     // the places, over the map
    void RenderPanel(); // the material and the source, at the top left
    void Destroy();
}
#endif
