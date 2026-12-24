#pragma once

#include <cmath>
#include <vector>

#include <glm/vec2.hpp>

// The outline of a rectangle with round corners, counter-clockwise, `steps` segments to a corner. No point comes twice:
// where a side has no length (the round ends of a bar, a dot) the curves of two corners share the point they meet at.
// Twice there, the fill folded over itself, and a translucent colour showed the fold as a light line (0.2.21).
inline std::vector<glm::vec2> RoundedOutline(float left, float bottom, float right, float top, float radius, int steps)
{
    constexpr float HalfPi = 1.57079632679490f;
    constexpr float Same = 0.01f; // pixels
    const auto same = [](const glm::vec2& a, const glm::vec2& b) {
        return std::fabs(a.x - b.x) < Same && std::fabs(a.y - b.y) < Same;
    };

    const glm::vec2 centers[4] = {glm::vec2(right - radius, top - radius), glm::vec2(left + radius, top - radius),
                                  glm::vec2(left + radius, bottom + radius), glm::vec2(right - radius, bottom + radius)};
    std::vector<glm::vec2> points;
    points.reserve(static_cast<size_t>(steps + 1) * 4);
    for (int corner = 0; corner < 4; ++corner)
        for (int step = 0; step <= steps; ++step)
        {
            const float angle = (static_cast<float>(corner) + static_cast<float>(step) / static_cast<float>(steps)) * HalfPi;
            const glm::vec2 point = centers[corner] + glm::vec2(std::cos(angle), std::sin(angle)) * radius;
            if (points.empty() || !same(point, points.back()))
                points.push_back(point);
        }
    if (points.size() > 1 && same(points.front(), points.back()))
        points.pop_back();
    return points;
}
