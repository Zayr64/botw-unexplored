#include "ShrineTexts.h"

#include <cstdlib>
#include <iostream>

namespace
{
    int failures = 0;

    void Check(bool condition, const char* what)
    {
        if (!condition)
        {
            std::cerr << "FAILED: " << what << "\n";
            ++failures;
        }
    }
}

int main()
{
    using ShrineTexts::Entry;
    std::unordered_map<uint32_t, Entry> entries;

    // Made-up shrines: one with a trial, one without, a Windows line end, and lines that do not read
    const std::string text = "# BOTW_COMPANION_SHRINES 1\n"
                             "12345\tFirst Shrine\tThe Made-up Trial\n"
                             "678\tSecond Shrine\t\r\n"
                             "notanumber\tBad\tLine\n"
                             "0\tZero\tHash\n"
                             "99999999999\tToo\tBig\n"
                             "42\t\tNo name\n"
                             "43\tToo\tmany\tfields\n"
                             "44\tToo few\n";
    Check(ShrineTexts::Parse(text, entries), "a shrines file reads");
    Check(entries.size() == 2, "only the two good lines");
    Check(entries.count(12345) && entries[12345].name == "First Shrine" && entries[12345].trial == "The Made-up Trial",
          "name and trial");
    Check(entries.count(678) && entries[678].name == "Second Shrine" && entries[678].trial.empty(),
          "an empty trial, without the carriage return");

    Check(!ShrineTexts::Parse("# BOTW_UNEXPLORED_QUESTS 2\n1\ta\tb\n", entries) && entries.empty(),
          "another file is not read");
    Check(!ShrineTexts::Parse("", entries), "an empty text is not read");
    // A file cut anywhere still reads or is refused, never crashes
    for (size_t cut = 0; cut <= text.size(); ++cut)
        ShrineTexts::Parse(text.substr(0, cut), entries);

    // The END line (0.2.12): the lines before it, so that a file cut on its way to the card shows; without it, a file
    // of before, still read
    DataFileEnd::Result end;
    Check(ShrineTexts::Parse(text + "END 9\n", entries, &end) && entries.size() == 2 &&
              end.status == DataFileEnd::Status::Complete && end.lines == 9,
          "a file with its END line reads");
    Check(ShrineTexts::Parse(text, entries, &end) && entries.size() == 2 && end.status == DataFileEnd::Status::NoEnd,
          "a file without it reads");
    Check(!ShrineTexts::Parse(text + "END 8\n", entries, &end) && entries.empty() &&
              end.status == DataFileEnd::Status::Cut,
          "a file whose END line does not match is refused");
    Check(!ShrineTexts::Parse(text + "END 9\n1\tAfter\tEnd\n", entries), "a line after END is refused");

    Check(!ShrineTexts::Load("/nonexistent/shrines.txt") && ShrineTexts::Find(12345) == nullptr, "no file, no texts");
    Check(ShrineTexts::LoadNote() == "no shrines.txt, shrine cards without the trial", "the log says there is no file");

    if (failures == 0)
        std::cout << "test_shrine_texts: ok\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
