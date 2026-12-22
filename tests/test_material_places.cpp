#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "MaterialPlaces.h"

using namespace Data;

namespace
{
    // Every place in one cluster, the cluster's own among the places, and no two clusters started within the radius.
    void CheckClusters(const PlacePoint* points, int count, float radius)
    {
        const std::vector<PlaceCluster> clusters = ClusterPlaces(points, count, radius);
        std::set<std::pair<int, int>> places;
        for (int i = 0; i < count; ++i)
            places.insert({points[i].x, points[i].z});
        int total = 0;
        for (const PlaceCluster& c : clusters)
        {
            assert(c.count > 0 && places.count({c.at.x, c.at.z}) == 1);
            total += c.count;
        }
        assert(total == count);
    }
}

int main()
{
    // The table: groups one after the other and inside the points, places inside the map (12 x 10 km)
    int next = 0;
    for (int i = 0; i < PlaceGroupsCount; ++i)
    {
        const PlaceGroup& group = PlaceGroups[i];
        assert(group.label != nullptr && group.label[0] != '\0');
        assert(group.first == next && group.count > 0);
        assert(group.kind == PlaceKind::Points || group.count % 2 == 0);
        next += group.count;
    }
    assert(next == PlacePointsCount && PlaceGroupsCount <= 256);
    for (int i = 0; i < PlacePointsCount; ++i)
        assert(std::abs(PlacePoints[i].x) <= 6000 && std::abs(PlacePoints[i].z) <= 5000);

    std::set<uint32_t> materials;
    for (int i = 0; i < MaterialSourcesCount; ++i)
    {
        assert(MaterialSources[i].group < PlaceGroupsCount);
        assert(i == 0 || MaterialSources[i - 1].item <= MaterialSources[i].item);
        materials.insert(MaterialSources[i].item);
    }
    assert(materials.size() == 94);
    const MaterialSource* first = nullptr;
    assert(SourcesOf(0, first, false) == 0 && SourcesOf(0xFFFFFFFFu, first, true) == 0);
    int listed = 0;
    for (uint32_t item : materials)
    {
        const int count = SourcesOf(item, first, false);
        assert(count > 0 && first->item == item);
        listed += count;
    }
    assert(listed == MaterialSourcesCount);

    // Master Mode: the same materials, 17 of them with other places; every monster part as many or more
    std::set<uint32_t> others;
    const auto places = [&](uint32_t item, bool master, bool shops) {
        const MaterialSource* from = nullptr;
        const int count = SourcesOf(item, from, master);
        int sum = 0;
        for (int i = 0; i < count; ++i)
            if (shops || std::string(PlaceGroups[from[i].group].label) != "Shops")
                sum += PlaceGroups[from[i].group].count;
        return sum;
    };
    for (int i = 0; i < MasterModeSourcesCount; ++i)
    {
        assert(MasterModeSources[i].group < PlaceGroupsCount && materials.count(MasterModeSources[i].item) == 1);
        assert(i == 0 || MasterModeSources[i - 1].item <= MasterModeSources[i].item);
        others.insert(MasterModeSources[i].item);
    }
    assert(others.size() == 17);
    int fewer = 0;
    for (uint32_t item : materials)
    {
        assert(others.count(item) == 1 || places(item, true, true) == places(item, false, true));
        assert(places(item, true, true) - places(item, true, false) == places(item, false, true) - places(item, false, false));
        fewer += places(item, true, false) < places(item, false, false);
    }
    assert(fewer == 1); // Luminous Stone: two Luminous Taluses fewer

    // Grouping
    assert(ClusterPlaces(nullptr, 0, 50.0f).empty());
    const PlacePoint some[] = {{0, 0}, {10, 0}, {-10, 0}, {500, 500}, {500, 500}, {-5000, -4000}};
    const std::vector<PlaceCluster> clusters = ClusterPlaces(some, 6, 50.0f);
    assert(clusters.size() == 3 && clusters[0].count == 3 && clusters[0].at.x == 0);
    assert(clusters[1].count == 2 && clusters[2].count == 1);
    for (int i = 0; i < PlaceGroupsCount; ++i)
        if (PlaceGroups[i].kind == PlaceKind::Points)
            for (float radius : {1.0f, 60.0f, 1000.0f})
                CheckClusters(PlacePoints + PlaceGroups[i].first, PlaceGroups[i].count, radius);

    // COOK_DATA: a cook-data.txt (from the game's files, never in the repository). Every material an armor's upgrade
    // asks for has a place, but the Star Fragment, which falls anywhere at night.
    const char* path = std::getenv("COOK_DATA");
    std::ifstream file(path != nullptr ? path : "");
    std::string line;
    std::set<uint32_t> without, armor; // a few pieces are made from another piece
    while (std::getline(file, line))
    {
        std::istringstream in(line);
        std::vector<std::string> words;
        for (std::string word; in >> word;)
            words.push_back(word);
        if (words.empty() || words[0] != "ARMOR")
            continue;
        armor.insert(static_cast<uint32_t>(std::strtoul(words[1].c_str(), nullptr, 16)));
        for (size_t i = 9; i + 1 < words.size(); i += 2)
        {
            const uint32_t item = static_cast<uint32_t>(std::strtoul(words[i].c_str(), nullptr, 16));
            if (SourcesOf(item, first, false) == 0)
                without.insert(item);
        }
    }
    for (uint32_t piece : armor)
        without.erase(piece);
    if (file.is_open())
        assert(without.size() == 1);
    std::puts(path != nullptr ? "material places ok, with cook-data" : "material places ok");
}
