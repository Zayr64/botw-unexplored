#include "Log.h"

#include <cstdio>
#include <iostream>
#include <fstream>
#include <dirent.h>

#include "SavefileIO.h"
#ifdef BOTW_COMPANION
#include <switch.h> // the clock
#endif

#ifdef BOTW_COMPANION
#define LOG_FOLDER "sdmc:/switch/botw-companion"
#else
#define LOG_FOLDER "sdmc:/switch/botw-unexplored"
#endif

#ifdef BOTW_COMPANION
#ifndef APP_VERSION_TEXT
#define APP_VERSION_TEXT "dev" // the Makefile gives APP_VERSION; the simulator does not
#endif
#endif

void LogInit()
{
    // Create main dir
    if (!SavefileIO::DirectoryExists(LOG_FOLDER))
        mkdir(LOG_FOLDER, 0777);

#ifdef BOTW_COMPANION
    // The last opening's log stays as log-1.txt (0.2.8: a crash followed by another opening lost it)
    remove(LOG_FOLDER "/log-1.txt");
    rename(LOG_FOLDER "/log.txt", LOG_FOLDER "/log-1.txt");
#endif
    // Clear the log
    std::ofstream file(LOG_FOLDER "/log.txt", std::ofstream::out | std::ofstream::trunc);
#ifdef BOTW_COMPANION
    // First, which version wrote it and when, by the console's clock (0.2.8: the folders of the logs were named by
    // hand to know)
    char when[32] = "unknown date";
    u64 now = 0;
    TimeCalendarTime calendar;
    TimeCalendarAdditionalInfo info;
    if (R_SUCCEEDED(timeGetCurrentTime(TimeType_LocalSystemClock, &now)) &&
        R_SUCCEEDED(timeToCalendarTimeWithMyRule(now, &calendar, &info)))
        snprintf(when, sizeof(when), "%04d-%02d-%02d %02d:%02d:%02d", calendar.year, calendar.month, calendar.day,
                 calendar.hour, calendar.minute, calendar.second);
    file << "BotW Companion " APP_VERSION_TEXT ", opened " << when << "\n";
#endif
    file.close();
}

void Log(std::string thing)
{
    LogSave(thing);
}

void Log(std::string thing, std::string arg)
{
    std::string joined = thing + " " + arg;
    LogSave(joined);
}

void Log(std::string thing, int arg)
{
    std::string joined = thing + " " + std::to_string(arg);
    LogSave(joined);
}

void Log(std::string thing, float arg)
{
    std::string joined = thing + " " + std::to_string(arg);
    LogSave(joined);
}

void Log(int thing)
{
    LogSave(std::to_string(thing));
}

void Log(float thing)
{
    LogSave(std::to_string(thing));
}

void LogSave(std::string thing)
{
    // Print to nxlink console
    std::cout << thing << "\n";

    std::ofstream file(LOG_FOLDER "/log.txt", std::ios::app); // Open file at end
    if (file.is_open())
        file << thing << "\n";

    file.close();
}