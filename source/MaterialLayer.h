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

    // Places of its own instead of a material's (0.2.17): the mini-bosses missing, or where a piece of armor is got.
    struct Place
    {
        glm::vec2 at;  // on the map
        int picture;   // in `pictures`
        int type;      // the Data::ObjectType of the object whose card says more, and its hash; 0 for none
        uint32_t hash;
        std::string text; // shown instead of its set's label when there is one: the shrine it is in
    };
    struct PlaceSet // one of the sources ZL/ZR go through
    {
        std::string name;
        std::string amount;
        std::string label;
        std::vector<Place> places;
        bool together; // near ones are one mark with their number, as a material's (0.2.18): the common enemies
    };
    // `overMap`: the map's icons stay, the places are pins over them, one in each set, the sets the nearest first.
    bool ShowPlaces(const std::vector<PlaceSet>& sets, const std::vector<std::string>& pictures, int first, bool overMap,
                    const glm::vec2& from);
    bool OverMap();
    const Place* CurrentPlace(); // the one the map went to; nullptr for a material, the areas or places drawn together
    bool ShowsPlaces();
    std::string PlaceName();     // its set's name and label: "Cap of the Wild: Chest · Forgotten Temple"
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
    void RenderPanel(float left); // the material and the source, at the top, from `left`
    void Destroy();
}
#endif
