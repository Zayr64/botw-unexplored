// The areas with the most missing materials together: what each has, that all are covered, and against a plain count.
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include "MaterialAreas.h"

using namespace Data;

int main()
{
    std::vector<uint32_t> items;
    std::set<uint32_t> withPlaces;
    for (int i = 0; i < MaterialSourcesCount; ++i)
    {
        if (items.empty() || items.back() != MaterialSources[i].item)
            items.push_back(MaterialSources[i].item);
        const PlaceGroup& group = PlaceGroups[MaterialSources[i].group];
        if (CountsForAreas(group))
        {
            assert(group.kind == PlaceKind::Points && std::string(group.label) != "Shops");
            withPlaces.insert(MaterialSources[i].item);
        }
    }

    int covered = -1;
    assert(BestAreas({}, covered, false).empty() && covered == 0);
    assert(BestAreas({0u, 0xFFFFFFFFu}, covered, true).empty() && covered == 0);

    const auto start = std::chrono::steady_clock::now();
    const std::vector<MaterialArea> areas = BestAreas(items, covered, false);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    // Every material with a place of its own is in an area, and no area is there for nothing
    assert(covered == static_cast<int>(withPlaces.size()));
    std::set<int> seen;
    int last = static_cast<int>(items.size());
    for (const MaterialArea& area : areas)
    {
        assert(area.newOnes > 0 && area.newOnes <= last && static_cast<int>(area.materials.size()) >= area.newOnes);
        last = area.newOnes;
        const size_t before = seen.size();
        for (const AreaMaterial& m : area.materials)
        {
            seen.insert(m.index);
            const std::vector<PlacePoint> places = PlacesInArea(items[static_cast<size_t>(m.index)], area.center, AreaRadius, false);
            assert(static_cast<int>(places.size()) == m.places && m.places > 0);
            for (const PlacePoint& p : places)
                assert(std::hypot(static_cast<double>(p.x - area.center.x), static_cast<double>(p.z - area.center.z)) <=
                       static_cast<double>(AreaRadius) + 0.01);
        }
        assert(static_cast<int>(seen.size() - before) == area.newOnes);
    }
    assert(seen.size() == withPlaces.size());
    // A material alone: one area, with as many places as the best circle has
    const std::vector<MaterialArea> one = BestAreas({*withPlaces.begin()}, covered, false);
    assert(one.size() == 1 && covered == 1 && one[0].newOnes == 1 && one[0].materials.size() == 1);
    // Master Mode covers the same materials with its own places
    int coveredInMaster = 0;
    const std::vector<MaterialArea> master = BestAreas(items, coveredInMaster, true);
    assert(coveredInMaster == static_cast<int>(withPlaces.size()) && !master.empty());
    printf("areas: ok (%zu materials, %zu with places, %zu areas, the first with %zu, %.1f ms)\n", items.size(),
           withPlaces.size(), areas.size(), areas[0].materials.size(), ms);
    return 0;
}
