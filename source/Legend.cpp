#include "Legend.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include "MapCompletion.h"

#include "Graphics/ShapeBatch.h"
#include "Graphics/Texture2D.h"
#include "Map.h"
#include "MapObject.hpp"
#include "SavefileIO.h"
#include "Localization.h"
#include "QuestMap.h"
#include "SwitchStyle.h"
#include "Ui.h"

namespace
{
    // The panel's header (from the top of the screen): the title and the line of the save, when drawn (0: not), and
    // the row of the map completion and the Hero's Path; then the seven rows of the columns, as tall as that one.
    struct PanelLayout
    {
        float tabs, source, header, rowHeight, rowGap;
        float RowsTop() const { return header + rowHeight + rowGap; }
    };

    // zayr28: the categories in two columns of seven in the panel's width, in this order. The first column what the
    // map completion asks for (Korok seeds, shrines, locations) and the world's places; the second the loot (the
    // chests, the walls that hide more) and then the enemies, looked up less (zayr29, chosen by the user over the
    // mini-bosses first and over the towers first): the camps and the mini-bosses, from the Lynels, the strongest, to
    // the Moldugas, only four (zayr41, chosen by the user over the camps with the loot). zayr40: the three chest
    // groups are one category, which leaves room for the enemy camps and the Lynels (the user's idea, over shorter
    // cells, no map completion and one category of mini-bosses).
    // Companion 0.2.5: the quests in two cells, those in progress and those to take (the user's idea, 02/12); the
    // Hero's Path, a line and not things to find, out of the columns to the header, beside the map completion (chosen by
    // the user, 02/12).
    // Companion 0.2.9, the order the user asked for on 04/12: Koroks, locations, shrines, towers, the quests and the
    // Great Fairies; the walls above the chests, and the Lynels just above the Moldugas, after the Hinoxes and Taluses.
    constexpr int Columns = 2;
    constexpr int RowsPerColumn = 7;
    constexpr int GridCells = Columns * RowsPerColumn;
    const IconButton::ButtonTypes GridOrder[] = {
        IconButton::Koroks, IconButton::Locations, IconButton::Shrines, IconButton::Towers,
        IconButton::ActiveQuests, IconButton::Quests, IconButton::GreatFairies,
        IconButton::Walls, IconButton::RareChests,
        IconButton::EnemyCamps, IconButton::Hinoxes, IconButton::Taluses, IconButton::Lynels, IconButton::Moldugas
    };
    constexpr IconButton::ButtonTypes HeaderKey = IconButton::HeroPath;
    static_assert(sizeof(GridOrder) / sizeof(GridOrder[0]) == GridCells, "Two full columns");
    static_assert(GridCells + 1 == LegendCategories::ButtonCount,
                  "Every legend category has a place: the key in the header or a cell of the columns");
    // Each a cell: icon and count on top, the name under them (chosen by the user over a panel twice as wide with
    // rows as before, 26/11)
    constexpr float ColumnGap = 12.0f;

    // The places up and down go through, around: the key in the header (0), then the first column and the second.
    constexpr int PlaceCount = GridCells + 1;

    IconButton::ButtonTypes TypeAt(int place)
    {
        return place <= 0 ? HeaderKey : GridOrder[place - 1];
    }

    int PlaceOf(int type)
    {
        for (int place = 0; place < PlaceCount; ++place)
            if (static_cast<int>(TypeAt(place)) == type)
                return place;
        return 1;
    }

    // Whether the panel draws a category's place and takes touches on it. The BotW Companion draws no key for the
    // Hero's Path: ZR shows or hides it and the map shows whether it is on (chosen by the user on 03/12, over a key that
    // only showed the distance and whether it was on).
    bool OnPanel(unsigned int type)
    {
#ifdef BOTW_COMPANION
        return static_cast<int>(type) != HeaderKey;
#else
        (void)type;
        return true;
#endif
    }

    float ColumnWidth()
    {
        return (Ui::PanelInner() - ColumnGap * (Columns - 1)) / Columns;
    }

    PanelLayout Layout()
    {
        const float height = Ui::Top() - (Ui::Bottom() + Ui::FooterHeight + 8.0f);
#ifdef BOTW_COMPANION
        // The BotW Companion: its header marks the section and shows where the data comes from, so neither the title nor
        // the line of the save (chosen by the user, 27/11, over dropping only the title and over shorter cells).
        PanelLayout layout = {0.0f, 0.0f, 18.0f, 0.0f, 5.0f};
#else
        PanelLayout layout = {52.0f, 76.0f, 88.0f, 0.0f, 5.0f};
#endif
        layout.rowHeight =
            std::max(30.0f, std::floor((height - layout.header) / (RowsPerColumn + 1)) - layout.rowGap);
        return layout;
    }

    // zayr33: the panel is the legend alone (the tabs Progress, Regions and Collection went out at the user's word); its
    // title stays where the tabs were, marked as the tab in use of BotW Compendium.
    constexpr float TitleScale = 0.38f;

    constexpr float RowRadius = SwitchStyle::Corner(8.0f);

    // The icons of a category with more than one: how big, against one alone, and from one to the next, each over
    // part of the one before (chosen by the user over smaller ones side by side and over a single chest)
    constexpr float MoreIconsSize = 0.92f;
    constexpr float MoreIconsStep = 12.0f;

    // zayr30: the cells as the Switch's own menus draw them. Neutral tiles, darker when the category is off; the one
    // selected in a pulsing cyan frame, a gap away, as on the HOME menu; whether the category shows, by a toggle as in
    // System Settings (chosen by the user over a check as when picking in the Album, and over the blue cells of zayr28).
    // zayr31: those pieces are in SwitchStyle, which BotW Compendium uses too.

    Localization::Text LabelOf(IconButton::ButtonTypes type)
    {
        switch (type)
        {
        case IconButton::RareChests: return Localization::Text::RareChests;
        case IconButton::Walls: return Localization::Text::Walls;
        case IconButton::HeroPath: return Localization::Text::HeroPath;
        case IconButton::Quests: return Localization::Text::QuestsToTakeLabel;
        case IconButton::ActiveQuests: return Localization::Text::QuestsInProgressLabel;
        case IconButton::Towers: return Localization::Text::Towers;
        case IconButton::GreatFairies: return Localization::Text::GreatFairies;
        case IconButton::EnemyCamps: return Localization::Text::EnemyCamps;
        case IconButton::Lynels: return Localization::Text::Lynels;
        default:
            // Koroks to Locations, in the order of the categories (as in Localization::Text)
            return static_cast<Localization::Text>(static_cast<int>(Localization::Text::Koroks) + static_cast<int>(type));
        }
    }

    // Opened and existing chests of one of the groups, or Lynels (those not in this game do not count).
    template <typename T>
    void CountChests(const MapObject<T>* chests, int count, int& found, int& total)
    {
        for (int i = 0; i < count; ++i)
        {
            if (chests[i].m_Excluded)
                continue;
            ++total;
            found += chests[i].m_Found;
        }
    }

    int MapEntriesFound()
    {
        // Visited or not, whatever the legend shows: the number is the game's.
        static_assert(Data::KoroksCount + Data::ShrineCount + Data::LocationsCount == MapCompletion::TotalEntries,
                      "Map completion total must match the tracked data");

        int found = 0;
        for (int i = 0; i < Data::KoroksCount; ++i) found += Map::m_Koroks[i].m_Found;
        for (int i = 0; i < Data::ShrineCount; ++i) found += Map::m_Shrines[i].m_Found;
        for (int i = 0; i < Data::LocationsCount; ++i) found += Map::m_Locations[i].m_Found;
        return found;
    }
}

Legend::Legend()
{
    m_Width = Ui::PanelWidth;
    const float left = Ui::PanelLeft();
    const float top = Ui::Top();
    const PanelLayout layout = Layout();
    const float columnWidth = ColumnWidth();

    m_Buttons.resize(IconButton::ButtonTypes::Count, nullptr);
    for (int place = 0; place < PlaceCount; place++)
    {
        // The key in the header's second column, the cells under it
        glm::vec2 corner(left + columnWidth + ColumnGap, top - layout.header);
        if (place > 0)
        {
            const int column = (place - 1) / RowsPerColumn, row = (place - 1) % RowsPerColumn;
            corner = glm::vec2(left + (columnWidth + ColumnGap) * column,
                               top - layout.RowsTop() - (layout.rowHeight + layout.rowGap) * row);
        }
        const IconButton::ButtonTypes type = TypeAt(place);
        m_Buttons[type] = new IconButton(type, corner, columnWidth, layout.rowHeight, true);
        m_Show[type] = false;
    }

    // Show these by default (as SettingsIO::Settings does)
    for (IconButton::ButtonTypes type : {IconButton::Koroks, IconButton::Shrines, IconButton::HeroPath, IconButton::Quests,
                                         IconButton::ActiveQuests, IconButton::Locations, IconButton::Towers,
                                         IconButton::GreatFairies})
        m_Buttons[type]->Click(this, true);

    // The first cell highlighted
    m_HighlightedButton = PlaceOf(IconButton::Koroks);
    UpdateSelectedButton();
}

void Legend::Update()
{
    const u64 buttonsPressed = padGetButtonsDown(Map::m_Pad);

    HidTouchScreenState state={0};
    if (hidGetTouchScreenStates(&state, 1))
    {
        // A new touch
        if (state.count != m_PrevTouchCount)
        {
            m_PrevTouchCount = state.count;

            if (state.count == 1)
            {
                // Convert to more suitable coords
                glm::vec2 touchPosition = Ui::FromScreen(glm::vec2(state.touches[0].x - Map::m_CameraWidth / 2,
                                                                   -(state.touches[0].y - Map::m_CameraHeight / 2)));

                for (unsigned int i = 0; i < m_Buttons.size(); i++)
                {
                    if (!OnPanel(i))
                        continue;
                    IconButton* button = m_Buttons[i];

                    float left = button->m_Position.x;
                    float right = button->m_Position.x + button->m_Width;
                    float top = button->m_Position.y;
                    float bottom = button->m_Position.y - button->m_Height;

                    if (touchPosition.x > left && touchPosition.x < right &&
                        touchPosition.y > bottom && touchPosition.y < top)
                    {
                        button->Click(this);

                        m_HighlightedButton = PlaceOf(static_cast<int>(i));
                        UpdateSelectedButton();

                        break;
                    }
                }
            }
        }
    }

#ifdef BOTW_COMPANION
    // Up and down go around the first column and the second: the Hero's Path has no key (see OnPanel).
    constexpr int FirstPlace = 1;
#else
    // Up and down go around: the key in the header, the first column, the second
    constexpr int FirstPlace = 0;
#endif
    constexpr int Places = PlaceCount - FirstPlace;
    if (buttonsPressed & HidNpadButton_Down)
    {
        m_HighlightedButton = FirstPlace + (m_HighlightedButton - FirstPlace + 1) % Places;
        UpdateSelectedButton();
    }
    if (buttonsPressed & HidNpadButton_Up)
    {
        m_HighlightedButton = FirstPlace + (m_HighlightedButton - FirstPlace + Places - 1) % Places;
        UpdateSelectedButton();
    }
    // Left and right go to the same row of the other column; the key stays
    const int cell = m_HighlightedButton - 1;
    if ((buttonsPressed & HidNpadButton_Right) && cell >= 0 && cell < RowsPerColumn)
    {
        m_HighlightedButton += RowsPerColumn;
        UpdateSelectedButton();
    }
    if ((buttonsPressed & HidNpadButton_Left) && cell >= RowsPerColumn)
    {
        m_HighlightedButton -= RowsPerColumn;
        UpdateSelectedButton();
    }
    if ((buttonsPressed & HidNpadButton_A) && m_HighlightedButton >= 0 && m_HighlightedButton < PlaceCount)
        m_Buttons[TypeAt(m_HighlightedButton)]->Click(this);
}

void Legend::UpdateSelectedButton()
{
    for (unsigned int i = 0; i < m_Buttons.size(); i++)
        m_Buttons[i]->m_IsSelected = false;

    m_Buttons[TypeAt(m_HighlightedButton)]->m_IsSelected = true;
}


void Legend::Render()
{
    const float left = Ui::PanelLeft();
    const float top = Ui::Top();
    const PanelLayout layout = Layout();
    Ui::PanelBackground();

    // The title, marked as the tab in use of BotW Compendium (SwitchStyle)
    if (layout.tabs > 0.0f)
    {
        const std::string& title = Localization::Get(Localization::Text::Legend);
        SwitchStyle::TabMark(Ui::Shapes(), left, left + Ui::TextWidth(title, TitleScale), top - layout.tabs);
        Ui::Text(title, glm::vec2(left, top - layout.tabs), TitleScale, SwitchStyle::TabTitleColor(true));
    }

    // Where the progress comes from
    if (layout.source > 0.0f)
    {
        glm::vec3 dotColor;
        bool hasDot = false;
        Ui::Text(Map::SourceText(dotColor, hasDot), glm::vec2(left, top - layout.source), 0.32f, Ui::Colors::TextDim);
    }

    // What the game calls map completion (Koroks, shrines and locations), in the header's first column as a cell's
    // count, name and bar, with no tile or toggle: it switches nothing. The Hero's Path key is in the second (not in the
    // BotW Companion, see OnPanel).
    const int found = MapEntriesFound();
    const float headerTop = top - layout.header;
    Ui::ProgressBar(left + 10.0f, headerTop - layout.rowHeight + 6.0f, ColumnWidth() - 20.0f, 3.0f,
                    static_cast<float>(found) / static_cast<float>(MapCompletion::TotalEntries), Ui::Colors::Gold);
    for (unsigned int i = 0; i < m_Buttons.size(); i++)
        if (OnPanel(i))
            m_Buttons[i]->DrawShapes();
    Ui::FlushShapes();
    // Until the save is read there is nothing to count (0.2.20: it said 0 of totals that were not this game's)
    Ui::Text(SavefileIO::LoadedSavefile ? MapCompletion::Format(MapCompletion::Hundredths(found), '.') : std::string("-"),
             glm::vec2(left + 10.0f, headerTop - 26.0f),
             0.38f, Ui::Colors::Text);
    Ui::Text(Localization::Get(Localization::Text::MapCompletionLong), glm::vec2(left + 10.0f, headerTop - 44.0f), Ui::SmallText,
             Ui::Colors::Text);

    for (unsigned int i = 0; i < m_Buttons.size(); i++)
    {
        if (!OnPanel(i))
            continue;
        m_Buttons[i]->DrawIcon();
        m_Buttons[i]->DrawText();
    }
}

bool Legend::IsPositionOnLegend(glm::vec2 position)
{
    const float left = Ui::Left();
    if (position.x > left && position.x < left + m_Width) {
        if (position.y > Ui::Bottom() && position.y < Ui::Top()) {
            return true;
        }
    }

    return false;
}

// The map shows only what is still missing.
bool Legend::ShouldShow(bool found) const
{
    return !found;
}

Legend::~Legend()
{
    for (unsigned int i = 0; i < m_Buttons.size(); i++)
        delete m_Buttons[i];
}

IconButton::IconButton(ButtonTypes type, glm::vec2 position, float width, float height, bool compact)
{
    m_Compact = compact;
    m_Width = width;
    m_Height = height;
    m_Position = position;
    m_Type = type;

    std::string iconPath;
    switch (type)
    {
    case Koroks: iconPath = "romfs:/korokseed.png"; break;
    case Shrines: iconPath = "romfs:/shrine.png"; break;
    case Hinoxes: iconPath = "romfs:/hinox.png"; break;
    case Taluses: iconPath = "romfs:/talus.png"; break;
    case Moldugas: iconPath = "romfs:/molduga.png"; break;
    case Locations: iconPath = "romfs:/location.png"; break;
    case RareChests:
        // The icons of the three groups, as on the map
        iconPath = Data::IconOf(Data::ChestGroup::Armor);
        for (Data::ChestGroup group : {Data::ChestGroup::Weapon, Data::ChestGroup::Material})
        {
            m_MoreIcons.emplace_back(new TexturedQuad());
            m_MoreIcons.back()->Create(Data::IconOf(group));
        }
        break;
    case Walls: iconPath = "romfs:/wall.png"; break;
    case HeroPath: iconPath = "romfs:/heropath.png"; break;
    case Quests:
        // Those that can be taken now and those that wait for something first, as on the map
        iconPath = "romfs:/quest.png";
        m_MoreIcons.emplace_back(new TexturedQuad());
        m_MoreIcons.back()->Create("romfs:/questlater.png");
        break;
    case ActiveQuests: iconPath = "romfs:/questactive.png"; break;
    case Towers: iconPath = "romfs:/tower.png"; break;
    case GreatFairies: iconPath = "romfs:/fairy.png"; break;
    case EnemyCamps: iconPath = "romfs:/camp.png"; break;
    case Lynels: iconPath = "romfs:/lynel.png"; break;
    default: break;
    }

    m_Icon.Create(iconPath);
    // Every icon about 28 pixels tall, whatever the size of its image.
    if (m_Icon.m_Texture && m_Icon.m_Texture->m_Height > 0)
        m_Icon.m_Scale = 28.0f / static_cast<float>(m_Icon.m_Texture->m_Height);
    m_Icon.m_Position = glm::vec2(position.x + 34.0f, position.y - height / 2.0f);
    if (compact)
    {
        // Icon and count on the first line, the name under them
        if (m_Icon.m_Texture && m_Icon.m_Texture->m_Height > 0)
            m_Icon.m_Scale = 24.0f / static_cast<float>(m_Icon.m_Texture->m_Height);
        m_Icon.m_Position = glm::vec2(position.x + 22.0f, position.y - 19.0f);
        if (!m_MoreIcons.empty())
        {
            // A little smaller, starting nearer the edge
            m_Icon.m_Scale *= MoreIconsSize;
            m_Icon.m_Position.x = position.x + 19.0f;
        }
        for (size_t i = 0; i < m_MoreIcons.size(); ++i)
        {
            TexturedQuad& icon = *m_MoreIcons[i];
            icon.m_Scale = m_Icon.m_Scale;
            icon.m_Position = m_Icon.m_Position + glm::vec2(MoreIconsStep * static_cast<float>(i + 1), 0.0f);
        }
    }
    for (const std::unique_ptr<TexturedQuad>& icon : m_MoreIcons)
        icon->m_ProjectionMatrix = Ui::Projection();
    m_Icon.m_ProjectionMatrix = Ui::Projection();
}

void IconButton::Count(int& found, int& total) const
{
    found = 0;
    total = 0;
    const auto add = [&](bool objectFound)
    {
        ++total;
        found += objectFound ? 1 : 0;
    };
    switch (m_Type)
    {
    case Koroks:
        for (int i = 0; i < Data::KoroksCount; ++i) add(Map::m_Koroks[i].m_Found);
        break;
    case Shrines:
        for (int i = 0; i < Data::ShrineCount; ++i) add(Map::m_Shrines[i].m_Found);
        if (SavefileIO::DlcShrinesAppear())
            for (int i = 0; i < Data::DLCShrineCount; ++i) add(Map::m_DLCShrines[i].m_Found);
        break;
    case Hinoxes:
        for (int i = 0; i < Data::HinoxesCount; ++i) add(Map::m_Hinoxes[i].m_Found);
        break;
    case Taluses:
        for (int i = 0; i < Data::TalusesCount; ++i) add(Map::m_Taluses[i].m_Found);
        break;
    case Moldugas:
        for (int i = 0; i < Data::MoldugasCount; ++i) add(Map::m_Moldugas[i].m_Found);
        break;
    case Locations:
        for (int i = 0; i < Data::LocationsCount; ++i) add(Map::m_Locations[i].m_Found);
        break;
    case RareChests:
        CountChests(Map::m_ArmorChests, Data::ArmorChestsCount, found, total);
        CountChests(Map::m_WeaponChests, Data::WeaponChestsCount, found, total);
        CountChests(Map::m_MaterialChests, Data::MaterialChestsCount, found, total);
        break;
    case EnemyCamps:
        CountChests(Map::m_Camps, static_cast<int>(Map::m_CampChests.size()), found, total);
        break;
    case Lynels:
        CountChests(Map::m_Lynels, Data::LynelsCount, found, total);
        break;
    case Walls:
        for (int i = 0; i < Data::WallsCount; ++i) add(Map::m_Walls[i].m_Found);
        break;
    case Quests:
        // Taken (in progress or done) out of the side and shrine quests of this game (the Expansion Pass ones only
        // with it): those not taken are the ones on the map. From zayr27 to Companion 0.2.4, done, when this
        // category had the quests in progress too.
        for (const QuestMap::Entry& quest : QuestMap::Entries())
            if (!quest.main && (!quest.dlc || SavefileIO::HasExpansionPass()))
                add(SavefileIO::IsProgressFlagSet(quest.startHash) || SavefileIO::IsProgressFlagSet(quest.finishHash));
        break;
    case ActiveQuests:
        // How many are in progress, main ones too (the total; none is found): no bar, only the number
        for (const QuestMap::Entry& quest : QuestMap::Entries())
            if ((!quest.dlc || SavefileIO::HasExpansionPass()) &&
                QuestMap::CurrentStep(quest, [](uint32_t hash) { return SavefileIO::IsProgressFlagSet(hash); }) >= 0)
                add(false);
        break;
    case Towers:
        for (int i = 0; i < Map::TowerCount; ++i) add(Map::m_Towers[i].m_Found);
        break;
    case GreatFairies:
        for (int i = 0; i < Map::FairyCount; ++i) add(Map::m_Fairies[i].m_Found);
        break;
    default:
        break;
    }
}

void IconButton::DrawShapes()
{
    const float left = m_Position.x, right = m_Position.x + m_Width;
    const float top = m_Position.y, bottom = m_Position.y - m_Height;
    ShapeBatch& shapes = Ui::Shapes();

    if (m_Compact)
    {
        if (m_IsSelected)
            SwitchStyle::SelectionFrame(shapes, left, bottom, right, top, RowRadius, Ui::Frame(),
                                        glm::vec3(Ui::Colors::Panel));
        shapes.AddRoundedRect(left, bottom, right, top, RowRadius, m_IsToggled ? SwitchStyle::TileOn : SwitchStyle::TileOff);
        SwitchStyle::Toggle(shapes, right - 9.0f, top - 10.0f, m_IsToggled);
        if (m_Type == HeroPath || m_Type == ActiveQuests)
            return; // a distance and a number, not a part of a whole
        int switchFound = 0, switchTotal = 0;
        Count(switchFound, switchTotal);
        Ui::ProgressBar(left + 10.0f, bottom + 6.0f, m_Width - 20.0f, 3.0f,
                        switchTotal > 0 ? static_cast<float>(switchFound) / static_cast<float>(switchTotal) : 0.0f,
                        m_IsToggled ? SwitchStyle::Cyan : Ui::Colors::TextDim);
        return;
    }

    if (m_IsSelected)
    {
        // An outline in the accent colour around an opaque row
        shapes.AddRoundedRect(left - 2.0f, bottom - 2.0f, right + 2.0f, top + 2.0f, RowRadius + 2.0f,
                              glm::vec4(Ui::Colors::Accent, 1.0f));
        shapes.AddRoundedRect(left, bottom, right, top, RowRadius,
                              m_IsToggled ? glm::vec4(0.17f, 0.36f, 0.48f, 1.0f) : glm::vec4(0.10f, 0.13f, 0.15f, 1.0f));
    }
    else
        shapes.AddRoundedRect(left, bottom, right, top, RowRadius, m_IsToggled ? Ui::Colors::RowOn : Ui::Colors::RowOff);

    if (m_Type == HeroPath)
        return; // a line, not things to find: no bar
    int found = 0, total = 0;
    Count(found, total);
    // 8 px from the bottom in rows of 44, less in the shorter rows of a big zoom.
    Ui::ProgressBar(left + 64.0f, bottom + std::min(8.0f, (m_Height - 24.0f) * 0.5f), m_Width - 64.0f - 14.0f, 4.0f,
                    total > 0 ? static_cast<float>(found) / static_cast<float>(total) : 0.0f,
                    m_IsToggled ? Ui::Colors::Accent : Ui::Colors::TextDim);
}

void IconButton::DrawIcon()
{
    // A category that is off looks faded
    m_Icon.m_Tint = glm::vec4(1.0f, 1.0f, 1.0f, m_IsToggled ? 1.0f : 0.4f);
    m_Icon.Render();
    for (const std::unique_ptr<TexturedQuad>& icon : m_MoreIcons)
    {
        icon->m_Tint = m_Icon.m_Tint;
        icon->Render();
    }
}

void IconButton::DrawText()
{
    int found = 0, total = 0;
    Count(found, total);

    const glm::vec3& color = m_IsToggled ? Ui::Colors::Text : Ui::Colors::TextDim;
    const float baseline = m_Position.y - std::max(19.0f, m_Height - 20.0f);
    const std::string& label = Localization::Get(LabelOf(m_Type));
    if (m_Compact)
        Ui::Text(label, glm::vec2(m_Position.x + 10.0f, m_Position.y - 44.0f), Ui::SmallText, color);
    else
        Ui::Text(label, glm::vec2(m_Position.x + 64.0f, baseline), 0.40f, color);
    std::string value = std::to_string(found) + "/" + std::to_string(total);
    if (m_Type == ActiveQuests)
        value = std::to_string(total);
    if (!SavefileIO::LoadedSavefile)
        value = "-";
    if (m_Type == HeroPath)
    {
        // How far Link has walked, as the path tells (in the region shown or not: the path is one).
        const double km = SavefileIO::HeroPathMeters() / 1000.0;
        char text[32];
        std::snprintf(text, sizeof(text), km >= 100.0 ? "%.0f km" : "%.1f km", km);
        value = SavefileIO::GetHeroPath().segments.empty() ? std::string("-") : std::string(text);
    }
    if (m_Compact)
        Ui::Text(value, glm::vec2(m_Position.x + 40.0f + (MoreIconsStep - 3.0f) * static_cast<float>(m_MoreIcons.size()),
                                  m_Position.y - 26.0f), 0.38f, color); // the toggle is on the right
    else
        Ui::Text(value, glm::vec2(m_Position.x + m_Width - 14.0f, baseline), 0.40f, color, ALIGN_RIGHT);
}

bool IconButton::Click(Legend* legend)
{
    return Click(legend, !m_IsToggled);
}

bool IconButton::Click(Legend* legend, bool toggled)
{
    m_IsToggled = toggled;
    legend->m_Show[m_Type] = m_IsToggled;
    return m_IsToggled;
}
