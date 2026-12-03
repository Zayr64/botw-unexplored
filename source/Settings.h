#pragma once

#include <array>
#include <iosfwd>

#include "LegendCategories.h"

namespace SettingsIO
{
    constexpr int CurrentVersion = 2;
    // One entry per legend category, in the place each release gave it:
    //    0-4  Koroks, shrines, Hinoxes, Taluses, Moldugas
    //    5    the names of the locations, which the app no longer draws (the locations came back as icons: 14)
    //    6    the display-mode button of the first releases
    //    7    the ordinary chests, which the app no longer draws
    //    8    the special chests. From zayr14 to zayr39, those with armor and key items, when 10 and 11 were two
    //         more categories; the three are one again, on if any of them was, and all three are written as it is
    //    9    the breakable walls
    //   10    the special chests with rare weapons, as entry 8
    //   11    the special chests with rare materials, as entry 8
    //   12    the Hero's Path
    //   13    the quests
    //   14    the locations not visited yet, as icons
    //   15    the towers not activated yet
    //   16    the fountains whose Great Fairy sleeps
    //   17    the enemy camps
    //   18    the Lynels
    //   19    the quests in progress (Companion 0.2.5; before, part of 13, and a file without it takes 13's value)
    // Entries 5 to 7 are still read and written, so that those files stay valid, and ignored by the app, like
    // showMode. The entries from 7 on go at the end of the file, past where a release without them stops
    // reading: the version is the same and each release reads the file of the other.
    constexpr size_t CategoryCount = 20;
    constexpr size_t RetiredEntries = 3;
    constexpr size_t BaseCategoryCount = 7;
    constexpr size_t SpecialChestsEntry = 8;
    constexpr size_t FirstSplitEntry = 10; // the two groups that were apart, up to the next one
    constexpr size_t HeroPathEntry = 12;   // after the two groups; a file that ends before it keeps it as it was
    constexpr size_t QuestsEntry = 13;
    constexpr size_t ActiveQuestsEntry = 19;
    static_assert(LegendCategories::ButtonCount + RetiredEntries + (HeroPathEntry - FirstSplitEntry) == CategoryCount,
                  "Every legend category needs a settings entry");

    // Where the legend category with this index is kept in Settings::visible.
    constexpr size_t CategoryIndex(size_t legendCategory)
    {
        constexpr size_t entries[LegendCategories::ButtonCount] = {0, 1, 2, 3, 4, 14, 8, 9, 13, 15, 16, 12, 17, 18, 19};
        return entries[legendCategory];
    }

    struct Settings
    {
        float cameraX = 0.0f;
        float cameraY = 0.0f;
        float zoom = 0.25f;
        bool legendOpen = true;
        std::array<bool, CategoryCount> visible = {{true, true, false, false, false, false, false, false, false, false,
                                                    false, false, true, true, true, true, true, false, false, true}};
        int showMode = 0;  // Kept in the file format for older releases; the app shows only what is missing.
        int language = -1; // Kept in the file format for older releases; the app is English only.
    };

    enum class LoadResult
    {
        Missing,
        Current,
        Legacy,
        Invalid,
        FutureVersion
    };

    LoadResult Load(std::istream& input, Settings& settings);
    bool Save(std::ostream& output, const Settings& settings);
}
