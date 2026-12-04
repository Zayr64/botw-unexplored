#include <cassert>
#include <cstdio>
#include <sstream>
#include <string>

#include "CompanionSettings.h"

namespace
{
    int Read(const std::string& text)
    {
        std::istringstream input(text);
        return CompanionSettings::ReadSection(input);
    }
}

int main()
{
    // Each section comes back as it was saved.
    for (int section = 0; section < CompanionSettings::Sections; section++)
    {
        std::ostringstream output;
        assert(CompanionSettings::WriteSection(output, section));
        assert(Read(output.str()) == section);
    }
    std::ostringstream output;
    assert(CompanionSettings::WriteSection(output, 3) && output.str() == "section=reserve\n");

    // Without a section, or with one it does not know: the map.
    assert(Read("") == 0);
    assert(Read("section=") == 0);
    assert(Read("section=armor\n") == 2); // 0.2.3, before the Reserve since 0.2.9
    assert(Read("section=reserve\n") == 3); // a file saved by 0.2.8 opens on the same tab
    assert(Read("section=amor\n") == 0);
    assert(Read("section=reserve and more\n") == 0);
    assert(Read("section=2\n") == 0);
    // Other lines are left out; a file edited on a PC, or without the last end of line, is read too.
    assert(Read("skin=sheikah\nsection=exp\nother\n") == 5);
    assert(Read("section=sell\r\n") == 4);
    assert(Read("section=dishes") == 1);

    // Not a section, or a file that cannot be written.
    std::ostringstream none;
    assert(!CompanionSettings::WriteSection(none, -1) && !CompanionSettings::WriteSection(none, CompanionSettings::Sections));
    assert(none.str().empty());
    std::ostringstream bad;
    bad.setstate(std::ios::badbit);
    assert(!CompanionSettings::WriteSection(bad, 1));

    std::printf("companion settings: ok\n");
    return 0;
}
