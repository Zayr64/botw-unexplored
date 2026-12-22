#include "MaterialAreas.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
    // The middles tried: every 100 m of the map
    constexpr int Cell = 100, MinX = -5000, MinZ = -4000, Columns = 101, Rows = 81;

    bool Inside(const Data::PlacePoint& p, int x, int z, float radius)
    {
        const float dx = static_cast<float>(p.x - x), dz = static_cast<float>(p.z - z);
        return dx * dx + dz * dz <= radius * radius;
    }

    template <typename Function> void EachPlace(uint32_t item, bool masterMode, Function function)
    {
        const Data::MaterialSource* first = nullptr;
        const int sources = Data::SourcesOf(item, first, masterMode);
        for (int s = 0; s < sources; ++s)
        {
            const Data::PlaceGroup& group = Data::PlaceGroups[first[s].group];
            if (Data::CountsForAreas(group))
                for (int i = 0; i < group.count; ++i)
                    function(Data::PlacePoints[group.first + i]);
        }
    }
}

bool Data::CountsForAreas(const PlaceGroup& group)
{
    return group.kind == PlaceKind::Points && std::strcmp(group.label, "Shops") != 0;
}

std::vector<Data::PlacePoint> Data::PlacesInArea(uint32_t item, const PlacePoint& center, float radius,
                                                 bool masterMode)
{
    std::vector<PlacePoint> places;
    EachPlace(item, masterMode, [&](const PlacePoint& p) {
        if (Inside(p, center.x, center.z, radius))
            places.push_back(p);
    });
    return places;
}

std::vector<Data::MaterialArea> Data::BestAreas(const std::vector<uint32_t>& items, int& covered, bool masterMode)
{
    constexpr int Cells = Columns * Rows;
    const int reach = static_cast<int>(std::ceil(AreaRadius / Cell));
    // How many places of each material a circle around each middle has
    std::vector<std::vector<uint16_t>> places(items.size());
    std::vector<int> enough(items.size(), 0); // 0: the material has no place that counts
    for (size_t m = 0; m < items.size(); ++m)
    {
        std::vector<uint16_t>& of = places[m];
        EachPlace(items[m], masterMode, [&](const PlacePoint& p) {
            if (of.empty())
                of.assign(Cells, 0);
            const int column = (p.x - MinX) / Cell, row = (p.z - MinZ) / Cell;
            for (int r = std::max(0, row - reach); r <= std::min(Rows - 1, row + reach + 1); ++r)
                for (int c = std::max(0, column - reach); c <= std::min(Columns - 1, column + reach + 1); ++c)
                    if (Inside(p, MinX + c * Cell, MinZ + r * Cell, AreaRadius))
                        ++of[static_cast<size_t>(r * Columns + c)];
        });
        if (!of.empty())
            enough[m] = std::min<int>(AreaEnoughPlaces, *std::max_element(of.begin(), of.end()));
    }

    std::vector<MaterialArea> areas;
    std::vector<bool> has(items.size(), false);
    covered = 0;
    for (;;)
    {
        int best = -1, bestNew = 0, bestAll = 0, bestPlaces = 0;
        for (int cell = 0; cell < Cells; ++cell)
        {
            int fresh = 0, all = 0, sum = 0;
            for (size_t m = 0; m < items.size(); ++m)
            {
                if (enough[m] == 0 || places[m][static_cast<size_t>(cell)] < enough[m])
                    continue;
                ++all;
                fresh += has[m] ? 0 : 1;
                sum += std::min<int>(places[m][static_cast<size_t>(cell)], 10); // many of one do not make up for few of others
            }
            if (fresh > bestNew || (fresh == bestNew && fresh > 0 && (all > bestAll || (all == bestAll && sum > bestPlaces))))
            {
                best = cell;
                bestNew = fresh;
                bestAll = all;
                bestPlaces = sum;
            }
        }
        if (best < 0)
            return areas;
        MaterialArea area;
        area.center = {static_cast<int16_t>(MinX + best % Columns * Cell), static_cast<int16_t>(MinZ + best / Columns * Cell)};
        area.newOnes = bestNew;
        for (size_t m = 0; m < items.size(); ++m)
            if (enough[m] != 0 && places[m][static_cast<size_t>(best)] >= enough[m])
            {
                area.materials.push_back({static_cast<int>(m), places[m][static_cast<size_t>(best)]});
                has[m] = true;
            }
        covered += bestNew;
        areas.push_back(area);
    }
}
