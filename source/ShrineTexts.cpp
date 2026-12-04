#include "ShrineTexts.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace
{
    std::unordered_map<uint32_t, ShrineTexts::Entry> s_Entries;
    bool s_Found = false;
    DataFileEnd::Result s_End;
    bool s_Read = false;

    bool ReadHash(const std::string& field, uint32_t& hash)
    {
        if (field.empty() || field.size() > 10 || field.find_first_not_of("0123456789") != std::string::npos)
            return false;
        const unsigned long long value = std::strtoull(field.c_str(), nullptr, 10);
        if (value == 0 || value > 0xFFFFFFFFull)
            return false;
        hash = static_cast<uint32_t>(value);
        return true;
    }
}

bool ShrineTexts::Parse(const std::string& text, std::unordered_map<uint32_t, Entry>& entries, DataFileEnd::Result* end)
{
    entries.clear();
    const DataFileEnd::Result fileEnd = DataFileEnd::Check(text.data(), text.size());
    if (end)
        *end = fileEnd;
    if (fileEnd.status == DataFileEnd::Status::Cut)
        return false;
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line))
        return false;
    if (!line.empty() && line.back() == '\r')
        line.pop_back();
    if (line != "# BOTW_COMPANION_SHRINES 1")
        return false;
    while (std::getline(in, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const size_t first = line.find('\t');
        const size_t second = first == std::string::npos ? std::string::npos : line.find('\t', first + 1);
        if (second == std::string::npos || line.find('\t', second + 1) != std::string::npos)
            continue;
        uint32_t hash = 0;
        Entry entry{line.substr(first + 1, second - first - 1), line.substr(second + 1)};
        if (!ReadHash(line.substr(0, first), hash) || entry.name.empty())
            continue;
        entries[hash] = entry;
    }
    return true;
}

bool ShrineTexts::Load(const std::string& path)
{
    s_End = DataFileEnd::Result();
    std::ifstream file(path, std::ios::binary);
    s_Found = static_cast<bool>(file);
    if (!file)
    {
        s_Entries.clear();
        return s_Read = false;
    }
    std::ostringstream text;
    text << file.rdbuf();
    return s_Read = Parse(text.str(), s_Entries, &s_End);
}

std::string ShrineTexts::LoadNote()
{
    char end[96];
    DataFileEnd::Describe(s_End, end, sizeof(end));
    if (!s_Found)
        return "no shrines.txt, shrine cards without the trial";
    if (s_End.status == DataFileEnd::Status::Cut)
        return "shrines.txt " + std::string(end) + ", shrine cards without the trial";
    if (!s_Read)
        return "shrines.txt of another version, shrine cards without the trial";
    return "shrines.txt: " + std::to_string(s_Entries.size()) + " shrines, " + end;
}

const ShrineTexts::Entry* ShrineTexts::Find(uint32_t hash)
{
    const auto found = s_Entries.find(hash);
    return found == s_Entries.end() ? nullptr : &found->second;
}
