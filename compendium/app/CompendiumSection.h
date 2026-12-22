#pragma once

#include <string>
#include <vector>

#include <glm/vec2.hpp>

#include <glm/vec3.hpp>
#include <switch.h>

class Font;

// BotW Companion (the single app, 26/11; the study is docs/estudo-app-unico.md in the project): the Compendium's four
// tabs are sections of the map's app, which owns the window, the buttons and the map. Here the header of every section
// (the map first, then Dishes, Reserve, Sell, EXP), the four tabs and their footer. L and R change the section.
// Built without BOTW_COMPANION, CompendiumMain.cpp keeps its own main() and is the BotW Compendium as before.
namespace CompendiumSection
{
    constexpr int Sections = 6; // 0 the map, then Dishes, Reserve, Armor (0.2.3), Sell and EXP

    // After EGL and the map: the shapes and the icons of the tabs. The tabs draw with the map's font (`font`, loaded once
    // for both since 0.2.12), on their own canvas. Nothing is read yet: the save and the cooking wait for the first visit
    // to a tab, so the map opens as fast as before.
    void Init(Font& font);
    void Destroy();

    // The section on the screen, and L or R pressed this frame. Returns the section to show from now on.
    int Switch(int section, u64 down);

    // One frame, drawn over what is already on the screen: the header always, and for the sections 1 to 4 the tab and
    // its footer, with the buttons of this frame. On the map (0) the header shows the map's own source of the data (the
    // brief text when there is no room for the long one).
    void Frame(int section, u64 down, u64 held, const std::string& mapSource, const std::string& mapSourceBrief,
               const glm::vec3& mapDot, bool mapHasDot);
    // The map's toast, to draw over the tab of this frame (the map draws its own).
    void Toast(const std::string& text, bool warning);
    // After the frame is on the screen: the slow work it asked for (reading the save, cooking).
    void AfterFrame(int section);

    // "-": the save or the running game is read again, the next time a tab is shown (or now, on a tab); when it is the
    // very same save (the game stands still behind the Album) the tabs stay as they are, with nothing cooked again.
    void Reload(int section);

    // The height of the header on the screen, in pixels: the map's panels start under it.
    float HeaderHeight();

    // A on a piece of the Armor tab (0.2.2): the places (world x, z) where it is got and what each is ("Chest · Lake
    // Tower"), for the map to show the one nearest Link. True once per press.
    struct ArmorRequest
    {
        std::string name;
        std::string picture; // the path of its icon
        std::vector<glm::vec2> points;
        std::vector<std::string> texts;
    };
    bool TakeArmorRequest(ArmorRequest& request);

    // A or Y on an enemy of EXP (0.2.17): the ones with a place on the map now, in the order of the tab, and the one
    // selected, to show first; or only what to say of one without a place. True once per press.
    struct BossRequest
    {
        struct Boss
        {
            std::string actor;
            std::string name;
            std::string amount;  // "7/10" kills
            std::string picture; // the path of its picture
        };
        std::vector<Boss> bosses;
        int first = -1;
        std::string none;
    };
    bool TakeBossRequest(BossRequest& request);

    // A on a material of the Reserve (0.2.15): the material, for the map to show where it is found. True once per press.
    struct MaterialRequest
    {
        uint32_t item = 0;
        std::string name;
        std::string amount;  // "7/94", or "+12" when it is enough
        std::string picture; // the path of its icon
    };
    bool TakeMaterialRequest(MaterialRequest& request);
    // Y on the Reserve (0.2.16): every material missing, for the map to show the areas with the most of them.
    bool TakeAreasRequest(std::vector<MaterialRequest>& materials);
}
