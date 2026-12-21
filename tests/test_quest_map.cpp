// The reader of quests.txt (QuestMap): what a good line gives, what is skipped, what is not such a file; the steps of
// version 2, the giver and reward of version 3 and the step a quest in progress is at.
// QUESTS_FILE: a real quests.txt (made from the game's files, never in the repository) to read too; with QUESTS_SAVE
// (a game_data.sav) the quests in progress in that save are counted.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "QuestMap.h"

int main()
{
    std::vector<QuestMap::Entry> entries;
    const std::string text =
        "# BOTW_UNEXPLORED_QUESTS 1\r\n"
        "side\t0\t1234\t5678\t0\t3352.40\t2138.81\tThe Weapon Connoisseur\tHateno Village\tA young man wants a weapon.\r\n"
        "shrine\t1\t42\t43\t44\t-10\t20.5\tA Name\t\t\n"
        "main\t0\t1\t2\t0\t0\t0\tNot a kind in version 1\tX\tY\n"
        "side\t0\t0\t2\t0\t0\t0\tNo start flag\tX\tY\n"
        "side\t0\t9\t2\t0\tabc\t0\tBad x\tX\tY\n"
        "side\t0\t9\t2\t0\t0\t0\t\tX\tY\n"
        "side\t0\t9\t2\t0\t0\t0\tToo few\n"
        "step\t1\t0\t\tNot in version 1\n";
    assert(QuestMap::Parse(text, entries));
    assert(entries.size() == 2);
    const QuestMap::Entry a = entries[0]; // a copy: entries is read again below
    assert(!a.shrine && !a.main && !a.dlc && a.startHash == 1234 && a.finishHash == 5678 && a.requiresHash == 0);
    assert(a.x > 3352.3f && a.x < 3352.5f && a.z > 2138.8f && a.z < 2138.9f);
    assert(a.name == "The Weapon Connoisseur" && a.location == "Hateno Village" &&
           a.description == "A young man wants a weapon.");
    assert(a.steps.empty() && a.giver.empty() && a.reward.empty());
    const QuestMap::Entry& b = entries[1];
    assert(b.shrine && b.dlc && b.requiresHash == 44 && b.x == -10.0f && b.location.empty() && b.description.empty());

    assert(!QuestMap::Parse("something else\nside\t0\t1\t2\t0\t0\t0\tA\tB\tC\n", entries) && entries.empty());
    assert(!QuestMap::Parse("", entries));
    assert(QuestMap::Parse("# BOTW_UNEXPLORED_QUESTS 1\n", entries) && entries.empty());
    QuestMap::FileInfo info;
    for (const char* header : {"# BOTW_UNEXPLORED_QUESTS 0\n", "# BOTW_UNEXPLORED_QUESTS x\n", "# BOTW_UNEXPLORED_QUESTS \n",
                               "# BOTW_UNEXPLORED_QUESTS 3 \n", "# BOTW_UNEXPLORED_QUESTS\n"})
        assert(!QuestMap::Parse(header, entries, &info) && info.found && info.version == 0);
    assert(!QuestMap::Load("this/file/does/not/exist.txt") && QuestMap::Entries().empty());
    assert(!QuestMap::LoadedFile().found && QuestMap::LoadNote() == "no quests.txt, no quests on the map");

    // Version 2: main quests, and the steps after each quest (all but the last)
    const std::string v2 =
        "# BOTW_UNEXPLORED_QUESTS 2\n"
        "side\t0\t100\t199\t0\t10\t20\tFour steps\tPlace\tFirst text\n"
        "step\t100\t0\t\tTaken: no marker\n"
        "step\t101\t0\t30.5,40,0\tGo there\n"
        "step\t102\t0\t1,2,0;3,4,777;5,6,0;7,8,0;9,9,0\tFind them\n"
        "main\t0\t300\t399\t0\t0\t0\tA main quest\t\t\n"
        "step\t300\t0\t\tStarted\n"
        "step\t301\t1\t\tFinish before the last step\n"
        "side\t0\t0\t2\t0\t0\t0\tSkipped quest\tX\tY\n"
        "step\t500\t0\t\tBelongs to the skipped quest\n"
        "shrine\t0\t600\t699\t0\t0\t0\tBad steps\t\t\n"
        "step\t600\t2\t\tBad end field\n"
        "step\t601\t0\t1,2\tBad marker\n"
        "step\t602\t0\t\n";
    assert(QuestMap::Parse(v2, entries));
    assert(entries.size() == 3);
    const QuestMap::Entry& four = entries[0];
    assert(four.steps.size() == 3 && four.steps[0].markers.empty() && four.steps[0].text == "Taken: no marker");
    assert(four.steps[1].markers.size() == 1 && four.steps[1].markers[0].x == 30.5f && four.steps[1].markers[0].z == 40.0f);
    assert(four.steps[2].markers.size() == QuestMap::MaxMarkers && four.steps[2].markers[1].offHash == 777);
    const QuestMap::Entry& mainQuest = entries[1];
    assert(mainQuest.main && !mainQuest.shrine && mainQuest.steps.size() == 2 && mainQuest.steps[1].ends);
    assert(entries[2].name == "Bad steps" && entries[2].steps.empty());
    assert(four.giver.empty() && four.reward.empty());

    // Version 3: version 2 with the giver and the reward after the description, either may be empty; a quest line
    // without them (ten fields) is skipped, with its steps
    const std::string v3 =
        "# BOTW_UNEXPLORED_QUESTS 3\n"
        "side\t0\t100\t199\t0\t10\t20\tWith both\tPlace\tText\tSomeone\t2 Things\n"
        "step\t100\t0\t\tTaken\n"
        "shrine\t0\t200\t299\t0\t0\t0\tWith neither\t\t\t\t\n"
        "side\t0\t300\t399\t0\t0\t0\tTen fields\tPlace\tText\n"
        "step\t300\t0\t\tBelongs to the skipped quest\n";
    std::vector<QuestMap::Entry> v3Entries;
    assert(QuestMap::Parse(v3, v3Entries));
    assert(v3Entries.size() == 2);
    assert(v3Entries[0].giver == "Someone" && v3Entries[0].reward == "2 Things" && v3Entries[0].description == "Text");
    assert(v3Entries[0].steps.size() == 1 && v3Entries[0].steps[0].text == "Taken");
    assert(v3Entries[1].shrine && v3Entries[1].giver.empty() && v3Entries[1].reward.empty() &&
           v3Entries[1].steps.empty());

    // A later version (0.2.12): read as version 3, the fields past its twelve (and past a step's five) left out; a
    // quest line short of them is still skipped. Until 0.2.12 such a file gave no quests at all.
    const std::string v4 =
        "# BOTW_UNEXPLORED_QUESTS 4\n"
        "side\t0\t100\t199\t0\t10\t20\tWith more\tPlace\tText\tSomeone\t2 Things\tA field to come\n"
        "step\t100\t0\t1,2,0\tTaken\tA step field to come\n"
        "side\t0\t300\t399\t0\t0\t0\tToo few\tPlace\tText\tSomeone\n";
    assert(QuestMap::Parse(v4, v3Entries, &info) && info.version == 4 && v3Entries.size() == 1);
    assert(v3Entries[0].giver == "Someone" && v3Entries[0].reward == "2 Things" && v3Entries[0].steps.size() == 1 &&
           v3Entries[0].steps[0].text == "Taken" && v3Entries[0].steps[0].markers.size() == 1);
    // Version 3 with a field more on a line: read too (it was skipped)
    assert(QuestMap::Parse("# BOTW_UNEXPLORED_QUESTS 3\nside\t0\t1\t2\t0\t0\t0\tA\tB\tC\tD\tE\tF\n", v3Entries) &&
           v3Entries.size() == 1 && v3Entries[0].reward == "E");
    // Version 2 stays exact: ten fields, five on a step
    assert(QuestMap::Parse("# BOTW_UNEXPLORED_QUESTS 2\nside\t0\t1\t2\t0\t0\t0\tA\tB\tC\tD\n", v3Entries) &&
           v3Entries.empty());

    // The END line (0.2.12): "END <the lines before it>", the last line that is not blank
    const std::string ended = v3 + "END 6\n";
    assert(QuestMap::Parse(ended, v3Entries, &info) && v3Entries.size() == 2 &&
           info.end.status == DataFileEnd::Status::Complete && info.end.lines == 6 && info.version == 3);
    assert(QuestMap::Parse(v3, v3Entries, &info) && v3Entries.size() == 2 && info.end.status == DataFileEnd::Status::NoEnd);
    // A line lost on the way, a line more, lines after it: refused
    assert(!QuestMap::Parse(v3 + "END 7\n", v3Entries, &info) && v3Entries.empty() &&
           info.end.status == DataFileEnd::Status::Cut && info.end.expected == 7 && info.end.lines == 6);
    assert(!QuestMap::Parse(v3 + "END 6\nside\t0\t9\t8\t0\t0\t0\tAfter\t\t\t\t\n", v3Entries));
    assert(!QuestMap::Parse(v3 + "END 6\nEND 7\n", v3Entries));
    // Windows line ends, spaces after the number and blank lines after it are fine
    std::string windows;
    for (char c : ended)
        windows += c == '\n' ? std::string("\r\n") : std::string(1, c);
    assert(QuestMap::Parse(windows, v3Entries, &info) && info.end.status == DataFileEnd::Status::Complete);
    assert(QuestMap::Parse(v3 + "END 6  \n\n \n", v3Entries, &info) && info.end.status == DataFileEnd::Status::Complete);
    // Not END lines: a file of before
    for (const char* other : {"END\n", "END x\n", "END 6x\n", "ENDS 6\n", " END 6\n"})
        assert(DataFileEnd::Check((v3 + other).data(), v3.size() + std::strlen(other)).status == DataFileEnd::Status::NoEnd);
    // Cut anywhere: refused or read, never a crash
    for (size_t cut = 0; cut <= ended.size(); ++cut)
        QuestMap::Parse(ended.substr(0, cut), v3Entries);

    // Which quest another one waits for (0.2.14), and what it has to reach
    const std::string waits =
        "# BOTW_UNEXPLORED_QUESTS 3\n"
        "side\t0\t100\t199\t0\t0\t0\tFirst\t\t\t\t\n"
        "step\t100\t0\t\tTaken\n"
        "step\t101\t0\t\tA step\n"
        "step\t102\t1\t\tAn early end\n"
        "side\t0\t200\t299\t199\t0\t0\tOnce done\t\t\t\t\n"
        "side\t0\t300\t399\t100\t0\t0\tOnce taken\t\t\t\t\n"
        "side\t0\t400\t499\t101\t0\t0\tAt a step\t\t\t\t\n"
        "side\t0\t500\t599\t102\t0\t0\tAt the early end\t\t\t\t\n"
        "side\t0\t600\t699\t777\t0\t0\tOf something else\t\t\t\t\n";
    std::vector<QuestMap::Entry> waiting;
    assert(QuestMap::Parse(waits, waiting) && waiting.size() == 6);
    const auto waitsFor = [&](int i) { return QuestMap::WaitsFor(waiting[i], waiting); };
    assert(waitsFor(0).quest == nullptr && waitsFor(5).quest == nullptr);
    assert(waitsFor(1).quest == &waiting[0] && waitsFor(1).until == QuestMap::Wait::Done);
    assert(waitsFor(2).quest == &waiting[0] && waitsFor(2).until == QuestMap::Wait::Taken);
    assert(waitsFor(3).quest == &waiting[0] && waitsFor(3).until == QuestMap::Wait::Step);
    assert(waitsFor(4).quest == &waiting[0] && waitsFor(4).until == QuestMap::Wait::Done);

    // Whether a quest can be taken: its dependency flag; the Expansion Pass's version flags, never in a save, count as
    // set with the Expansion Pass (0.2.12)
    const auto crc32 = [](const char* text) {
        uint32_t crc = 0xFFFFFFFFu;
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p; p++)
        {
            crc ^= *p;
            for (int k = 0; k < 8; k++)
                crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
        return ~crc;
    };
    assert(QuestMap::IsExpansionPassVersionFlag(crc32("HasAoCVer2")) &&
           QuestMap::IsExpansionPassVersionFlag(crc32("HasAoCVer3")) &&
           !QuestMap::IsExpansionPassVersionFlag(crc32("HasAoCVer1")) && !QuestMap::IsExpansionPassVersionFlag(0));
    QuestMap::Entry dlcQuest;
    dlcQuest.dlc = true;
    dlcQuest.requiresHash = crc32("HasAoCVer3");
    const auto none = [](uint32_t) { return false; };
    assert(!QuestMap::CanBeTaken(dlcQuest, none, false) && QuestMap::CanBeTaken(dlcQuest, none, true));
    dlcQuest.requiresHash = crc32("Water_Relic_Finish"); // another quest first: the save tells
    assert(!QuestMap::CanBeTaken(dlcQuest, none, true));
    assert(QuestMap::CanBeTaken(dlcQuest, [&](uint32_t hash) { return hash == crc32("Water_Relic_Finish"); }, false));
    dlcQuest.requiresHash = 0;
    assert(QuestMap::CanBeTaken(dlcQuest, none, false));

    // The step a quest is at: the last one whose flag is set, once taken; -1 when not taken, done or ended early
    std::set<uint32_t> set;
    const auto isSet = [&set](uint32_t hash) { return set.count(hash) > 0; };
    assert(QuestMap::CurrentStep(four, isSet) == -1); // not taken
    set = {100};
    assert(QuestMap::CurrentStep(four, isSet) == 0);
    assert(QuestMap::ActiveMarkers(four, 0, isSet).empty()); // no marker: the map shows where it was taken
    set = {100, 101};
    assert(QuestMap::CurrentStep(four, isSet) == 1 && QuestMap::ActiveMarkers(four, 1, isSet).size() == 1);
    set = {100, 101, 102};
    assert(QuestMap::CurrentStep(four, isSet) == 2 && QuestMap::ActiveMarkers(four, 2, isSet).size() == 4);
    set.insert(777); // one of them found: its marker goes
    const std::vector<QuestMap::Marker> left = QuestMap::ActiveMarkers(four, 2, isSet);
    assert(left.size() == 3 && left[1].x == 5.0f);
    set.insert(199); // done
    assert(QuestMap::CurrentStep(four, isSet) == -1);
    set = {300};
    assert(QuestMap::CurrentStep(mainQuest, isSet) == 0);
    set = {300, 301}; // the step that ends it
    assert(QuestMap::CurrentStep(mainQuest, isSet) == -1);
    set = {101}; // a later flag without the quest taken: not in progress
    assert(QuestMap::CurrentStep(four, isSet) == -1);
    assert(QuestMap::CurrentStep(a, [](uint32_t) { return true; }) == -1); // version 1: no steps
    assert(QuestMap::ActiveMarkers(four, 7, isSet).empty() && QuestMap::ActiveMarkers(four, -1, isSet).empty());

    if (const char* path = std::getenv("QUESTS_FILE"))
    {
        assert(QuestMap::Load(path));
        const size_t count = QuestMap::Entries().size();
        int regions = 0, steps = 0, mains = 0, versionWaits = 0;
        for (const QuestMap::Entry& entry : QuestMap::Entries())
        {
            regions += QuestMap::RegionOf(entry.startHash) >= 0;
            steps += static_cast<int>(entry.steps.size());
            mains += entry.main;
            versionWaits += QuestMap::IsExpansionPassVersionFlag(entry.requiresHash);
            assert(!QuestMap::IsExpansionPassVersionFlag(entry.requiresHash) || entry.dlc);
        }
        std::printf("%s: %zu quests (%d main), %d steps, %d with a region, %d waiting for a version of the DLC\n", path,
                    count, mains, steps, regions, versionWaits);
        std::printf("%s: %s\n", path, QuestMap::LoadNote().c_str());
        assert(count > 100 && QuestMap::LoadedFile().version >= 3);
        int waits[3] = {0, 0, 0}; // for another quest to be taken, reach a step or be done
        for (const QuestMap::Entry& entry : QuestMap::Entries())
        {
            const QuestMap::WaitedQuest waited = QuestMap::WaitsFor(entry, QuestMap::Entries());
            if (waited.quest != nullptr)
                ++waits[static_cast<int>(waited.until)];
        }
        std::printf("%s: waiting for another quest: %d taken, %d at a step, %d done\n", path, waits[0], waits[1], waits[2]);
        assert(waits[0] == 3 && waits[1] == 3 && waits[2] == 14);
        if (const char* savePath = std::getenv("QUESTS_SAVE"))
        {
            std::ifstream file(savePath, std::ios::binary);
            const std::string data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            assert(data.size() > 0x20);
            std::unordered_map<uint32_t, uint32_t> values;
            for (size_t off = 0x0C; off + 8 <= data.size(); off += 8)
            {
                uint32_t hash = 0, value = 0;
                std::memcpy(&hash, data.data() + off, 4);
                std::memcpy(&value, data.data() + off + 4, 4);
                values.emplace(hash, value);
            }
            const auto inSave = [&values](uint32_t hash) {
                const auto found = values.find(hash);
                return found != values.end() && found->second != 0;
            };
            int inProgress = 0, marked = 0;
            for (const QuestMap::Entry& entry : QuestMap::Entries())
            {
                const int step = QuestMap::CurrentStep(entry, inSave);
                if (step < 0)
                    continue;
                ++inProgress;
                marked += !QuestMap::ActiveMarkers(entry, step, inSave).empty();
            }
            std::printf("%s: %d quests in progress, %d with the game's marker\n", savePath, inProgress, marked);
        }
    }
    std::printf("quest map: ok\n");
    return 0;
}
