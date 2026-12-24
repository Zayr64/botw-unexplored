#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>

#include "Graphics/RoundedOutline.h"

namespace
{
    // The shortest edge, the one that closes the outline too.
    float ShortestEdge(const std::vector<glm::vec2>& points)
    {
        float shortest = 1e9f;
        for (size_t i = 0; i < points.size(); ++i)
        {
            const glm::vec2 edge = points[(i + 1) % points.size()] - points[i];
            shortest = std::min(shortest, std::sqrt(edge.x * edge.x + edge.y * edge.y));
        }
        return shortest;
    }

    // Every corner turns left: convex, counter-clockwise.
    bool Convex(const std::vector<glm::vec2>& points)
    {
        const size_t count = points.size();
        for (size_t i = 0; i < count; ++i)
        {
            const glm::vec2 a = points[(i + 1) % count] - points[i];
            const glm::vec2 b = points[(i + 2) % count] - points[(i + 1) % count];
            if (a.x * b.y - a.y * b.x <= 0.0f)
                return false;
        }
        return true;
    }
}

int main()
{
    // The dots of the EXP tab, 9 by 9, where the four sides have no length: 10 to an enemy, in its four columns.
    for (float left : {30.0f, 276.5f, 523.0f, 769.5f})
        for (int dot = 0; dot < 10; ++dot)
        {
            const float x = left + 64.0f + 13.0f * static_cast<float>(dot);
            for (float y : {284.0f, 215.6f, 147.3f})
            {
                const std::vector<glm::vec2> points = RoundedOutline(x, y, x + 9.0f, y + 9.0f, 4.5f, 4);
                assert(points.size() == 16);
                assert(ShortestEdge(points) > 1.0f && Convex(points));
            }
        }
    // A bar with round ends: the two short sides have no length.
    const std::vector<glm::vec2> bar = RoundedOutline(100.0f, 50.0f, 400.0f, 58.0f, 4.0f, 4);
    assert(bar.size() == 18 && ShortestEdge(bar) > 1.0f && Convex(bar));
    // A card: every side has a length, every point stays.
    const std::vector<glm::vec2> card = RoundedOutline(30.0f, 200.0f, 270.0f, 262.0f, 10.0f, 5);
    assert(card.size() == 24 && ShortestEdge(card) > 1.0f && Convex(card));
    std::printf("rounded outline: ok\n");
    return 0;
}
