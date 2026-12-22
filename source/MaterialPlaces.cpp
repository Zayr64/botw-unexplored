#include "MaterialPlaces.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace
{
    int Find(const Data::MaterialSource* table, int size, uint32_t item, const Data::MaterialSource*& first)
    {
        const Data::MaterialSource* const end = table + size;
        first = std::lower_bound(table, end, item,
                                 [](const Data::MaterialSource& s, uint32_t value) { return s.item < value; });
        int count = 0;
        while (first + count < end && first[count].item == item)
            ++count;
        return count;
    }
}

int Data::SourcesOf(uint32_t item, const MaterialSource*& first, bool masterMode)
{
    const int count = masterMode ? Find(MasterModeSources, MasterModeSourcesCount, item, first) : 0;
    return count > 0 ? count : Find(MaterialSources, MaterialSourcesCount, item, first);
}

std::vector<Data::PlaceCluster> Data::ClusterPlaces(const PlacePoint* points, int count, float radius)
{
    std::vector<PlaceCluster> clusters;
    if (points == nullptr || count <= 0)
        return clusters;
    radius = std::max(radius, 1.0f);
    const auto cell = [radius](int16_t v) { return static_cast<int>(std::floor(static_cast<float>(v) / radius)); };
    const auto key = [](int x, int z) { return static_cast<int64_t>(x) * 1000003 + z; };
    std::unordered_map<int64_t, std::vector<int>> grid;
    for (int i = 0; i < count; ++i)
        grid[key(cell(points[i].x), cell(points[i].z))].push_back(i);

    std::vector<bool> taken(count, false);
    std::vector<int> members;
    for (int i = 0; i < count; ++i)
    {
        if (taken[i])
            continue;
        members.clear();
        const int cx = cell(points[i].x), cz = cell(points[i].z);
        for (int x = cx - 1; x <= cx + 1; ++x)
            for (int z = cz - 1; z <= cz + 1; ++z)
            {
                const auto found = grid.find(key(x, z));
                if (found == grid.end())
                    continue;
                for (int other : found->second)
                    if (!taken[other] && std::hypot(static_cast<float>(points[other].x - points[i].x),
                                                    static_cast<float>(points[other].z - points[i].z)) <= radius)
                    {
                        taken[other] = true;
                        members.push_back(other);
                    }
            }
        float middleX = 0.0f, middleZ = 0.0f;
        for (int m : members)
        {
            middleX += points[m].x;
            middleZ += points[m].z;
        }
        middleX /= static_cast<float>(members.size());
        middleZ /= static_cast<float>(members.size());
        const int nearest = *std::min_element(members.begin(), members.end(), [&](int a, int b) {
            return std::hypot(points[a].x - middleX, points[a].z - middleZ) <
                   std::hypot(points[b].x - middleX, points[b].z - middleZ);
        });
        clusters.push_back({points[nearest], static_cast<int>(members.size())});
    }
    return clusters;
}
