#include "BloodMoon.h"

#include <cmath>
#include <cstring>

#include "ShrineFlags.h"

namespace
{
    constexpr float Day = 360.0f;             // timeToFloat(24, 0)
    constexpr float Threshold = 7.0f * Day;   // mBloodMoonTimer > 7_days
    constexpr float SecondsPerUnit = 4.0f;    // 1/4 unit a second
    constexpr int FramesPerSecond = 30;
    constexpr float Step = 0.25f / 30.0f;     // DefaultTimeStep, a frame at 30 frames a second
    constexpr int MaxFrames = 11 * 24 * 60 * FramesPerSecond; // 11 days of the game: more than it can take

    float AsFloat(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    int MinutesOf(float units)
    {
        return static_cast<int>(std::ceil(units * SecondsPerUnit / 60.0f));
    }

    // TimeMgr::calc_ frame by frame until the Blood Moon, 0 if it does not come. A sum of the distances is not enough:
    // each step is rounded to a 32-bit float, more roughly the bigger the timer. Started at a midnight, it is 15 s of
    // play short of 7 days at the 7th one, and the Blood Moon comes a day (24 min) later than the sum says. Six of the
    // user's saves show the same rounding: the timer gains 0.36% on the time of day between 512 and 1024 (01/12).
    int FramesToBloodMoon(float timer, float time)
    {
        bool tonight = false;
        for (int frames = 1; frames <= MaxFrames; ++frames)
        {
            time += Step;
            if (time >= Day)
            {
                time -= Day;
                if (tonight)
                    return frames;
                if (timer > Threshold)
                {
                    timer = 0.0f;
                    tonight = true;
                }
            }
            timer += Step;
        }
        return 0;
    }
}

void BloodMoon::Take(uint32_t hash, uint32_t value, Input& input)
{
    static const uint32_t timer = ShrineFlags::Crc32("WM_BloodyMoonTimer");
    static const uint32_t time = ShrineFlags::Crc32("WM_Time");
    static const uint32_t bloodyDay = ShrineFlags::Crc32("WM_BloodyDay");
    static const uint32_t leftPlateau = ShrineFlags::Crc32("FirstTouchdown");
    static const uint32_t endReserve = ShrineFlags::Crc32("WM_bloodyEndReserveTimer");

    if (hash == timer)
    {
        input.timer = AsFloat(value);
        input.hasTimer = true;
    }
    else if (hash == time)
    {
        input.time = AsFloat(value);
        input.hasTime = true;
    }
    else if (hash == bloodyDay)
        input.bloodyDay = value != 0;
    else if (hash == leftPlateau)
        input.leftPlateau = value != 0;
    else if (hash == endReserve)
        std::memcpy(&input.endReserve, &value, sizeof(input.endReserve));
}

BloodMoon::Estimate BloodMoon::Next(const Input& input)
{
    Estimate estimate;
    if (!input.hasTimer || !input.hasTime || !std::isfinite(input.timer) || !std::isfinite(input.time))
        return estimate;

    float time = std::fmod(input.time, Day);
    if (time < 0.0f)
        time += Day;
    const int clock = static_cast<int>(time * 4.0f) % (24 * 60); // 4 minutes of the world's clock per unit
    estimate.hour = clock / 60;
    estimate.minute = clock % 60;

    if (!input.leftPlateau)
    {
        estimate.status = Status::NotStarted;
        return estimate;
    }

    const float toMidnight = Day - time;
    // WM_BloodyDay stays set for a while after a Blood Moon (WM_bloodyEndReserveTimer counts down then): only before it
    // does it mean tonight.
    if (input.bloodyDay && input.endReserve <= 0)
    {
        estimate.status = Status::Tonight;
        estimate.minutesOfPlay = MinutesOf(toMidnight);
        return estimate;
    }

    // Until a midnight with the timer past 7 days (WM_BloodyDay set), then one more day.
    const int frames = input.timer >= 0.0f ? FramesToBloodMoon(input.timer, time) : 0;
    if (frames == 0)
        return estimate;
    estimate.status = Status::Counting;
    estimate.minutesOfPlay = (frames + 60 * FramesPerSecond - 1) / (60 * FramesPerSecond);
    return estimate;
}
