#include <cassert>
#include <sstream>
#include <string>
#include <vector>

#include "Settings.h"
#include "Utf8.h"

int main()
{
    SettingsIO::Settings expected;
    expected.cameraX = 12.5f;
    expected.cameraY = -8.0f;
    expected.zoom = 1.5f;
    expected.legendOpen = false;
    expected.visible[3] = true;
    expected.visible[SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::RareChests)] = true;
    expected.showMode = 2;
    expected.language = 1;

    std::stringstream current;
    assert(SettingsIO::Save(current, expected));
    SettingsIO::Settings actual;
    assert(SettingsIO::Load(current, actual) == SettingsIO::LoadResult::Current);
    assert(actual.cameraX == expected.cameraX && actual.cameraY == expected.cameraY && actual.zoom == expected.zoom);
    assert(!actual.legendOpen && actual.visible[3] && actual.showMode == 2 && actual.language == 1);
    assert(!actual.visible[7] && actual.visible[8]);
    // The two groups that were apart are written as the special chests, for the releases that have the three.
    assert(actual.visible[10] && actual.visible[11]);

    // The legend categories keep their places in the file; the entries of the names of the locations (5), of
    // the old display-mode button (6) and of the ordinary chests (7) are skipped.
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::Moldugas) == 4, "");
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::RareChests) == 8, "");
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::Walls) == 9, "");
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::HeroPath) == 12, "");
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::Quests) == 13, "");
    // The locations came back as icons in a new entry, not in their old one (5), which older files may have on
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::Locations) == 14, "");
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::Towers) == 15, "");
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::GreatFairies) == 16, "");
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::EnemyCamps) == 17, "");
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::Lynels) == 18, "");
    static_assert(SettingsIO::CategoryIndex(LegendCategories::ButtonTypes::ActiveQuests) == 19, "");

    // A release from before the chests reads header, version, 4 values, 7 entries, showMode and language, and
    // stops: the file starts with exactly those lines, and the chests come after them.
    std::vector<std::string> lines;
    {
        std::stringstream written;
        assert(SettingsIO::Save(written, expected));
        std::string line;
        while (std::getline(written, line))
            lines.push_back(line);
    }
    assert(lines.size() == 28);
    assert(lines[0] == "BOTW_UNEXPLORED_SETTINGS" && lines[1] == "2" && lines[5] == "0");
    assert(lines[6 + 3] == "1" && lines[13] == "2" && lines[14] == "1");
    assert(lines[15] == "0" && lines[16] == "1" && lines[17] == "0" && lines[18] == "1" && lines[19] == "1");
    assert(lines[20] == "1"); // the Hero's Path, on unless switched off
    assert(lines[21] == "1"); // the quests, on unless switched off
    assert(lines[22] == "1"); // the locations, on unless switched off
    assert(lines[23] == "1" && lines[24] == "1"); // the towers and the fountains, the same
    assert(lines[25] == "0" && lines[26] == "0"); // the enemy camps and the Lynels, off unless switched on
    assert(lines[27] == "1"); // the quests in progress, on unless switched off

    // The file of a release before the quests in progress had their own entry (up to Companion 0.2.4) ends one line
    // earlier: they show as the quests did, on or off.
    for (int quests = 0; quests < 2; ++quests)
    {
        std::string file;
        for (size_t i = 0; i < 27; ++i)
            file += (i == 21 ? std::to_string(quests) : lines[i]) + "\n";
        std::stringstream beforeActive(file);
        SettingsIO::Settings fromBeforeActive;
        fromBeforeActive.visible[19] = quests == 0;
        assert(SettingsIO::Load(beforeActive, fromBeforeActive) == SettingsIO::LoadResult::Current);
        assert(fromBeforeActive.visible[13] == (quests == 1) && fromBeforeActive.visible[19] == (quests == 1));
    }
    // With its own entry, each is as written.
    {
        std::string file;
        for (size_t i = 0; i < 28; ++i)
            file += (i == 21 ? std::string("0") : lines[i]) + "\n";
        std::stringstream apartFile(file);
        SettingsIO::Settings separate;
        assert(SettingsIO::Load(apartFile, separate) == SettingsIO::LoadResult::Current);
        assert(!separate.visible[13] && separate.visible[19]);
    }

    // The file of a release before the Hero's Path (zayr19 and before) ends one line earlier: the entry keeps the value
    // it had (on by default).
    const std::string beforePathFile =
        "BOTW_UNEXPLORED_SETTINGS\n2\n4\n-5\n0.5\n1\n1\n1\n0\n0\n0\n1\n0\n0\n-1\n0\n1\n1\n0\n1\n";
    SettingsIO::Settings defaults;
    assert(defaults.visible[12] && defaults.visible[13] && defaults.visible[14] && !defaults.visible[5]);
    std::stringstream beforePath(beforePathFile);
    SettingsIO::Settings fromBeforePath;
    assert(SettingsIO::Load(beforePath, fromBeforePath) == SettingsIO::LoadResult::Current);
    assert(fromBeforePath.visible[12] && fromBeforePath.visible[11] && fromBeforePath.visible[13] &&
           fromBeforePath.visible[14]);
    // Switched off, it stays off.
    std::stringstream pathOff(beforePathFile + "0\n");
    SettingsIO::Settings pathOffSettings;
    assert(SettingsIO::Load(pathOff, pathOffSettings) == SettingsIO::LoadResult::Current && !pathOffSettings.visible[12]);

    // The file of a release before the enemy camps (zayr39 and before) ends two lines earlier: the towers and the
    // fountains are as written, and the camps and the Lynels stay off.
    std::stringstream beforeCamps(beforePathFile + "1\n1\n1\n0\n1\n");
    SettingsIO::Settings fromBeforeCamps;
    assert(SettingsIO::Load(beforeCamps, fromBeforeCamps) == SettingsIO::LoadResult::Current);
    assert(!fromBeforeCamps.visible[15] && fromBeforeCamps.visible[16]);
    assert(!fromBeforeCamps.visible[17] && !fromBeforeCamps.visible[18]);

    // The file of the release with chests and no walls ends one line earlier: the walls stay off.
    std::stringstream beforeWalls("BOTW_UNEXPLORED_SETTINGS\n2\n4\n-5\n0.5\n1\n1\n1\n0\n0\n0\n1\n0\n0\n-1\n1\n1\n");
    SettingsIO::Settings fromBeforeWalls;
    assert(SettingsIO::Load(beforeWalls, fromBeforeWalls) == SettingsIO::LoadResult::Current);
    assert(fromBeforeWalls.visible[7] && fromBeforeWalls.visible[8] && !fromBeforeWalls.visible[9]);
    // It had the special chests switched on: so are the entries of the two groups.
    assert(fromBeforeWalls.visible[10] && fromBeforeWalls.visible[11]);
    // The same from the file of a release with the walls, here with the special chests off.
    std::stringstream beforeGroups("BOTW_UNEXPLORED_SETTINGS\n2\n4\n-5\n0.5\n1\n1\n1\n0\n0\n0\n1\n0\n0\n-1\n1\n0\n1\n");
    SettingsIO::Settings fromBeforeGroups;
    fromBeforeGroups.visible[10] = true;
    assert(SettingsIO::Load(beforeGroups, fromBeforeGroups) == SettingsIO::LoadResult::Current);
    assert(!fromBeforeGroups.visible[8] && fromBeforeGroups.visible[9]);
    assert(!fromBeforeGroups.visible[10] && !fromBeforeGroups.visible[11]);

    // The file of a release with the three groups apart (zayr14 to zayr39): the special chests show if any of them
    // did, whichever it was, and do not when none did.
    const std::string apart = "BOTW_UNEXPLORED_SETTINGS\n2\n4\n-5\n0.5\n1\n1\n1\n0\n0\n0\n1\n0\n0\n-1\n0\n";
    for (int on = 0; on < 4; ++on) // none, armor, weapons, materials
    {
        const auto line = [on](int group) { return std::string(on == group ? "1\n" : "0\n"); };
        std::stringstream file(apart + line(1) + "0\n" + line(2) + line(3) + "1\n1\n1\n1\n1\n");
        SettingsIO::Settings joined;
        assert(SettingsIO::Load(file, joined) == SettingsIO::LoadResult::Current);
        assert(joined.visible[8] == (on != 0) && joined.visible[10] == (on != 0) && joined.visible[11] == (on != 0));
        assert(!joined.visible[9] && joined.visible[12]);
        std::stringstream saved;
        assert(SettingsIO::Save(saved, joined));
        SettingsIO::Settings again;
        assert(SettingsIO::Load(saved, again) == SettingsIO::LoadResult::Current);
        assert(again.visible == joined.visible);
        // Switched off in the legend, it stays off
        joined.visible[8] = false;
        std::stringstream off;
        assert(SettingsIO::Save(off, joined));
        assert(SettingsIO::Load(off, again) == SettingsIO::LoadResult::Current);
        assert(!again.visible[8] && !again.visible[10] && !again.visible[11]);
    }

    // ...and its file, which ends before the chests, is read with them switched off.
    std::stringstream older("BOTW_UNEXPLORED_SETTINGS\n2\n4\n-5\n0.5\n1\n1\n1\n0\n0\n0\n1\n0\n0\n-1\n");
    SettingsIO::Settings fromOlder;
    assert(SettingsIO::Load(older, fromOlder) == SettingsIO::LoadResult::Current);
    assert(fromOlder.cameraX == 4.0f && fromOlder.visible[1] && fromOlder.visible[5]);
    assert(!fromOlder.visible[7] && !fromOlder.visible[8] && !fromOlder.visible[10] && !fromOlder.visible[11]);
    std::stringstream badChest("BOTW_UNEXPLORED_SETTINGS\n2\n4\n-5\n0.5\n1\n1\n1\n0\n0\n0\n1\n0\n0\n-1\nyes\n");
    assert(SettingsIO::Load(badChest, fromOlder) == SettingsIO::LoadResult::Invalid);

    std::stringstream legacy("4\n-5\n0.5\n1\n1\n0\n0\n0\n0\n0\n0\n");
    assert(SettingsIO::Load(legacy, actual) == SettingsIO::LoadResult::Legacy);
    assert(actual.cameraX == 4.0f && actual.visible[0] && !actual.visible[1]);

    std::stringstream empty;
    assert(SettingsIO::Load(empty, actual) == SettingsIO::LoadResult::Missing);
    std::stringstream invalid("BOTW_UNEXPLORED_SETTINGS\n2\nnan\n");
    assert(SettingsIO::Load(invalid, actual) == SettingsIO::LoadResult::Invalid);
    std::stringstream future("BOTW_UNEXPLORED_SETTINGS\n99\n");
    assert(SettingsIO::Load(future, actual) == SettingsIO::LoadResult::FutureVersion);

    assert(Utf8::Decode("ASCII") == U"ASCII");
    assert(Utf8::Decode("Русский") == U"Русский");
    assert(Utf8::Decode("Español") == U"Español");
    assert(Utf8::Decode("\xF0\x9F\x97\xBA") == U"🗺");
    assert(Utf8::Decode("\xF0\x28\x8C\x28") == U"\uFFFD(\uFFFD(");
}
