#include "QuestMap.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "ProgressData.h"

namespace
{
    const std::string Header = "# BOTW_UNEXPLORED_QUESTS ";
    std::vector<QuestMap::Entry> s_Entries;
    std::vector<uint32_t> s_Flags;
    QuestMap::FileInfo s_File;

    // The version of a first line "# BOTW_UNEXPLORED_QUESTS <n>"; 0 when it is not one.
    int VersionOf(const std::string& line)
    {
        if (line.compare(0, Header.size(), Header) != 0 || line.size() == Header.size() || line.size() > Header.size() + 6)
            return 0;
        int version = 0;
        for (size_t i = Header.size(); i < line.size(); ++i)
        {
            if (line[i] < '0' || line[i] > '9')
                return 0;
            version = version * 10 + (line[i] - '0');
        }
        return version;
    }

    std::vector<std::string> SplitTabs(const std::string& line)
    {
        std::vector<std::string> fields;
        size_t start = 0;
        for (;;)
        {
            const size_t tab = line.find('\t', start);
            fields.push_back(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
            if (tab == std::string::npos)
                return fields;
            start = tab + 1;
        }
    }

    bool ParseHash(const std::string& text, uint32_t& value)
    {
        char* end = nullptr;
        const unsigned long parsed = std::strtoul(text.c_str(), &end, 10);
        if (text.empty() || *end != '\0' || parsed > 0xFFFFFFFFul)
            return false;
        value = static_cast<uint32_t>(parsed);
        return true;
    }

    bool ParseFloat(const std::string& text, float& value)
    {
        char* end = nullptr;
        value = std::strtof(text.c_str(), &end);
        return !text.empty() && *end == '\0';
    }

    // "x,z,offHash;..." (or empty) into markers; false if any does not read.
    bool ParseMarkers(const std::string& text, std::vector<QuestMap::Marker>& markers)
    {
        markers.clear();
        if (text.empty())
            return true;
        std::istringstream list(text);
        std::string item;
        while (std::getline(list, item, ';'))
        {
            const size_t a = item.find(','), b = a == std::string::npos ? a : item.find(',', a + 1);
            QuestMap::Marker marker;
            if (b == std::string::npos || !ParseFloat(item.substr(0, a), marker.x) ||
                !ParseFloat(item.substr(a + 1, b - a - 1), marker.z) || !ParseHash(item.substr(b + 1), marker.offHash))
                return false;
            if (static_cast<int>(markers.size()) < QuestMap::MaxMarkers)
                markers.push_back(marker);
        }
        return true;
    }
}

bool QuestMap::Parse(const std::string& text, std::vector<Entry>& entries, FileInfo* info)
{
    entries.clear();
    FileInfo file;
    file.found = true;
    file.end = DataFileEnd::Check(text.data(), text.size());
    std::istringstream input(text);
    std::string line;
    if (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        file.version = VersionOf(line);
    }
    if (info)
        *info = file;
    if (file.version == 0 || file.end.status == DataFileEnd::Status::Cut)
        return false;
    // Version 2 added the steps and the main quests, version 3 the giver and the reward; a later one is read as
    // version 3, its fields past those of version 3 left out (until 0.2.12 a later version, or a field more, was not
    // read at all).
    const bool v3 = file.version >= 3;
    const bool v2 = file.version >= 2;
    const size_t fields = v3 ? 12 : 10;
    bool lastKept = false; // whether the steps that follow belong to a quest that was read
    while (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const std::vector<std::string> f = SplitTabs(line);
        if (v2 && !f.empty() && f[0] == "step")
        {
            Step step;
            if (lastKept && (v3 ? f.size() >= 5 : f.size() == 5) && ParseHash(f[1], step.flagHash) &&
                (f[2] == "0" || f[2] == "1") && ParseMarkers(f[3], step.markers))
            {
                step.ends = f[2] == "1";
                step.text = f[4];
                entries.back().steps.push_back(step);
            }
            continue;
        }
        lastKept = false;
        if ((v3 ? f.size() < fields : f.size() != fields) ||
            (f[0] != "side" && f[0] != "shrine" && !(v2 && f[0] == "main")) || (f[1] != "0" && f[1] != "1"))
            continue;
        Entry entry;
        entry.shrine = f[0] == "shrine";
        entry.main = f[0] == "main";
        entry.dlc = f[1] == "1";
        if (!ParseHash(f[2], entry.startHash) || !ParseHash(f[3], entry.finishHash) ||
            !ParseHash(f[4], entry.requiresHash) || !ParseFloat(f[5], entry.x) || !ParseFloat(f[6], entry.z) ||
            entry.startHash == 0 || f[7].empty())
            continue;
        entry.name = f[7];
        entry.location = f[8];
        entry.description = f[9];
        if (v3)
        {
            entry.giver = f[10];
            entry.reward = f[11];
        }
        entries.push_back(entry);
        lastKept = true;
    }
    return true;
}

bool QuestMap::Load(const std::string& path)
{
    s_Entries.clear();
    s_Flags.clear();
    s_File = FileInfo();
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return false;
    std::ostringstream text;
    text << file.rdbuf();
    if (!Parse(text.str(), s_Entries, &s_File))
        return false;
    for (const Entry& entry : s_Entries)
    {
        s_Flags.insert(s_Flags.end(), {entry.startHash, entry.finishHash, entry.requiresHash});
        for (const Step& step : entry.steps)
        {
            s_Flags.push_back(step.flagHash);
            for (const Marker& marker : step.markers)
                s_Flags.push_back(marker.offHash);
        }
    }
    std::sort(s_Flags.begin(), s_Flags.end());
    s_Flags.erase(std::unique(s_Flags.begin(), s_Flags.end()), s_Flags.end());
    if (!s_Flags.empty() && s_Flags.front() == 0)
        s_Flags.erase(s_Flags.begin());
    return true;
}

const std::vector<uint32_t>& QuestMap::Flags()
{
    return s_Flags;
}

const QuestMap::FileInfo& QuestMap::LoadedFile()
{
    return s_File;
}

std::string QuestMap::LoadNote()
{
    char end[96];
    DataFileEnd::Describe(s_File.end, end, sizeof(end));
    if (!s_File.found)
        return "no quests.txt, no quests on the map";
    if (s_File.version == 0)
        return "quests.txt of another version, no quests on the map";
    if (s_File.end.status == DataFileEnd::Status::Cut)
        return "quests.txt " + std::string(end) + ", no quests on the map";
    return "quests.txt version " + std::to_string(s_File.version) + ", " + std::to_string(s_Entries.size()) +
           " quests, " + end;
}

const std::vector<QuestMap::Entry>& QuestMap::Entries()
{
    return s_Entries;
}

int QuestMap::CurrentStep(const Entry& entry, const std::function<bool(uint32_t)>& isSet)
{
    if (entry.steps.empty() || !isSet(entry.startHash) || (entry.finishHash != 0 && isSet(entry.finishHash)))
        return -1;
    int current = 0; // taken: at the first step at least
    for (int i = static_cast<int>(entry.steps.size()) - 1; i > 0; --i)
    {
        if (entry.steps[i].flagHash != 0 && isSet(entry.steps[i].flagHash))
        {
            current = i;
            break;
        }
    }
    return entry.steps[current].ends ? -1 : current;
}

bool QuestMap::IsExpansionPassVersionFlag(uint32_t hash)
{
    return hash == 0x7609de2cu   // CRC32 of HasAoCVer2: The Master Trials
           || hash == 0x010eeebau; // CRC32 of HasAoCVer3: The Champions' Ballad
}

bool QuestMap::CanBeTaken(const Entry& entry, const std::function<bool(uint32_t)>& isSet, bool expansionPass)
{
    return entry.requiresHash == 0 || isSet(entry.requiresHash) ||
           (expansionPass && IsExpansionPassVersionFlag(entry.requiresHash));
}

QuestMap::WaitedQuest QuestMap::WaitsFor(const Entry& entry, const std::vector<Entry>& quests)
{
    WaitedQuest waited;
    if (entry.requiresHash == 0)
        return waited;
    for (const Entry& quest : quests)
    {
        if (quest.finishHash == entry.requiresHash)
            waited.until = Wait::Done;
        else if (quest.startHash == entry.requiresHash)
            waited.until = Wait::Taken;
        else
        {
            const Step* step = nullptr;
            for (const Step& candidate : quest.steps)
                if (candidate.flagHash == entry.requiresHash)
                    step = &candidate;
            if (step == nullptr)
                continue;
            waited.until = step->ends ? Wait::Done : Wait::Step;
        }
        waited.quest = &quest;
        break;
    }
    return waited;
}

bool QuestMap::IsDone(const Entry& entry, const std::function<bool(uint32_t)>& isSet)
{
    if (entry.finishHash != 0 && isSet(entry.finishHash))
        return true;
    if (entry.steps.empty() || !isSet(entry.startHash))
        return false;
    for (const Step& step : entry.steps)
        if (step.ends && step.flagHash != 0 && isSet(step.flagHash))
            return true;
    return false;
}

std::vector<QuestMap::Marker> QuestMap::ActiveMarkers(const Entry& entry, int step,
                                                      const std::function<bool(uint32_t)>& isSet)
{
    std::vector<Marker> markers;
    if (step < 0 || step >= static_cast<int>(entry.steps.size()))
        return markers;
    for (const Marker& marker : entry.steps[step].markers)
        if (marker.offHash == 0 || !isSet(marker.offHash))
            markers.push_back(marker);
    return markers;
}

int QuestMap::RegionOf(uint32_t startHash)
{
    for (int i = 0; i < Data::QuestsCount; ++i)
        if (Data::Quests[i].startHash == startHash)
            return Data::Quests[i].region;
    return -1;
}
