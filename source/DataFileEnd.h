#pragma once

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// The last line of the data files the PC makes for the SD card (cook-data.txt, quests.txt, shrines.txt; Companion
// 0.2.12): "END <the number of lines before it>", so that a file cut or mangled on its way to the card shows. The
// files of before have no such line and are still read: the app and the files reach the console at different times.
// A file cut before its END line looks like one of those; the log says which it was taken for.
namespace DataFileEnd
{
    enum class Status
    {
        Complete, // the END line, with the count of the lines before it
        NoEnd,    // no END line: a file of before (or cut before its last line)
        Cut,      // an END line whose count is not the lines before it, or lines after it
    };

    struct Result
    {
        Status status = Status::NoEnd;
        int lines = 0;    // the lines before the END line (every line of the file without one)
        int expected = 0; // what the END line says (0 without one)
    };

    namespace Detail
    {
        // "END <digits>", spaces or a carriage return after it allowed; false for anything else.
        inline bool ReadEnd(const char* line, const char* eol, int& value)
        {
            if (eol - line < 5 || strncmp(line, "END ", 4) != 0)
                return false;
            const char* p = line + 4;
            if (p >= eol || *p < '0' || *p > '9')
                return false;
            long n = 0;
            while (p < eol && *p >= '0' && *p <= '9' && n < 100000000)
                n = n * 10 + (*p++ - '0');
            while (p < eol && (*p == ' ' || *p == '\r'))
                p++;
            if (p != eol)
                return false;
            value = static_cast<int>(n);
            return true;
        }

        inline bool Blank(const char* line, const char* eol)
        {
            for (; line < eol; line++)
                if (*line != ' ' && *line != '\t' && *line != '\r')
                    return false;
            return true;
        }
    }

    // Looks for the END line of a whole file's text. It has to be the last line that is not blank.
    inline Result Check(const char* text, size_t size)
    {
        Result result;
        const char* p = text;
        const char* end = text + size;
        int index = 0;
        int endAt = -1;
        bool after = false; // a line that is not blank after an END line
        while (p < end)
        {
            const char* eol = static_cast<const char*>(memchr(p, '\n', static_cast<size_t>(end - p)));
            if (!eol)
                eol = end;
            int value = 0;
            if (!Detail::Blank(p, eol))
            {
                after = after || endAt >= 0;
                if (Detail::ReadEnd(p, eol, value))
                {
                    endAt = index;
                    result.expected = value;
                }
            }
            index++;
            p = eol + 1;
        }
        if (endAt < 0)
        {
            result.lines = index;
            return result;
        }
        result.lines = endAt;
        result.status = !after && result.expected == endAt ? Status::Complete : Status::Cut;
        return result;
    }

    // For the log: "END checked, N lines", "no END line: an older file, not checked", "cut: END says N lines, M before
    // it".
    inline void Describe(const Result& r, char* out, size_t size)
    {
        if (r.status == Status::Complete)
            snprintf(out, size, "END checked, %d lines", r.lines);
        else if (r.status == Status::NoEnd)
            snprintf(out, size, "no END line: an older file, not checked");
        else
            snprintf(out, size, "cut: END says %d lines, %d before it", r.expected, r.lines);
    }
}
