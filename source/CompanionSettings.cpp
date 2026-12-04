#ifdef BOTW_COMPANION
#include "CompanionSettings.h"

#include <istream>
#include <ostream>
#include <string>

namespace
{
    const std::string SectionKey = "section=";
    // By name: the order of the sections may change.
    const char* const SectionNames[CompanionSettings::Sections] = {"map", "dishes", "armor", "reserve", "sell", "exp"};
}

int CompanionSettings::ReadSection(std::istream& input)
{
    std::string line;
    while (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r') // edited on a PC
            line.pop_back();
        if (line.compare(0, SectionKey.size(), SectionKey) != 0)
            continue;
        for (int i = 0; i < Sections; i++)
            if (line.compare(SectionKey.size(), std::string::npos, SectionNames[i]) == 0)
                return i;
    }
    return 0;
}

bool CompanionSettings::WriteSection(std::ostream& output, int section)
{
    if (section < 0 || section >= Sections)
        return false;
    output << SectionKey << SectionNames[section] << '\n';
    output.flush();
    return output.good();
}
#endif
