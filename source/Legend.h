#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Graphics/Quad.h"
#include "LegendCategories.h"

class Legend;

// One category of the legend: icon, name, how many were found and a switch to show it on the map.
class IconButton
{
public:
    using ButtonTypes = LegendCategories::ButtonTypes;
    static constexpr ButtonTypes Koroks = ButtonTypes::Koroks;
    static constexpr ButtonTypes Shrines = ButtonTypes::Shrines;
    static constexpr ButtonTypes Hinoxes = ButtonTypes::Hinoxes;
    static constexpr ButtonTypes Taluses = ButtonTypes::Taluses;
    static constexpr ButtonTypes Moldugas = ButtonTypes::Moldugas;
    static constexpr ButtonTypes Locations = ButtonTypes::Locations;
    static constexpr ButtonTypes RareChests = ButtonTypes::RareChests;
    static constexpr ButtonTypes Walls = ButtonTypes::Walls;
    static constexpr ButtonTypes Quests = ButtonTypes::Quests;
    static constexpr ButtonTypes Towers = ButtonTypes::Towers;
    static constexpr ButtonTypes GreatFairies = ButtonTypes::GreatFairies;
    static constexpr ButtonTypes HeroPath = ButtonTypes::HeroPath;
    static constexpr ButtonTypes EnemyCamps = ButtonTypes::EnemyCamps;
    static constexpr ButtonTypes Lynels = ButtonTypes::Lynels;
    static constexpr ButtonTypes ActiveQuests = ButtonTypes::ActiveQuests;

public:
    // Position is the top-left corner
    IconButton(ButtonTypes type, glm::vec2 position, float width, float height, bool compact = false);

    void DrawShapes();
    void DrawIcon();
    void DrawText();

    bool Click(Legend* legend);
    bool Click(Legend* legend, bool toggled);

    // How many of this category were found, and how many there are.
    void Count(int& found, int& total) const;

public:
    TexturedQuad m_Icon;
    std::vector<std::unique_ptr<TexturedQuad>> m_MoreIcons; // after the first, for a category with more than one

    bool m_IsSelected = false;
    bool m_IsToggled = false;

    ButtonTypes m_Type = ButtonTypes::Koroks;
    bool m_Compact = false; // a cell of the narrow two-column legend: icon and count, the name under them

    glm::vec2 m_Position;
    float m_Width = 0.0f;
    float m_Height = 0.0f;
};

class Legend
{
public:
    Legend();

    void Update();
    void Render();

    bool IsPositionOnLegend(glm::vec2 position);
    void UpdateSelectedButton();
    bool ShouldShow(bool found) const;

    ~Legend();

public:
    std::vector<IconButton*> m_Buttons;

    float m_Width = 380.0f;

    int m_PrevTouchCount = 0;

    int m_HighlightedButton = 0; // a place: the key in the header, then the columns (Legend.cpp); not a category

    bool m_IsOpen = true;

    bool m_Show[LegendCategories::ButtonCount];
};
