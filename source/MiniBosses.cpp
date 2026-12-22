#ifdef BOTW_COMPANION
#include "MiniBosses.h"

#include "BossTypes.h"
#include "EnemyPlaces.h"
#include "HiddenShrines.h"
#include "Lynels.h"
#include "Map.h"
#include "MapObject.hpp"
#include "SavefileIO.h"
#include "ShrineTexts.h"

#include <algorithm>

#include <glm/geometric.hpp>

namespace
{
    constexpr float MapScale = 0.25f; // the map's units in a metre

    // The enemy of each type, by its actor, as in cook-data.txt.
    const char* ActorOf(Data::BossType type)
    {
        switch (type)
        {
        case Data::BossType::RedHinox: return "Enemy_Giant_Junior";
        case Data::BossType::BlueHinox: return "Enemy_Giant_Middle";
        case Data::BossType::BlackHinox: return "Enemy_Giant_Senior";
        case Data::BossType::Stalnox:
        case Data::BossType::StalnoxAllDay: return "Enemy_Giant_Bone";
        case Data::BossType::StoneTalus: return "Enemy_Golem_Junior";
        case Data::BossType::LuminousTalus: return "Enemy_Golem_Middle";
        case Data::BossType::RareTalus: return "Enemy_Golem_Senior";
        case Data::BossType::IgneoTalus: return "Enemy_Golem_Fire";
        case Data::BossType::FrostTalus: return "Enemy_Golem_Ice";
        case Data::BossType::Count: break;
        }
        return "";
    }

    const char* ActorOf(Data::LynelType type)
    {
        switch (type)
        {
        case Data::LynelType::Red: return "Enemy_Lynel_Junior";
        case Data::LynelType::Blue: return "Enemy_Lynel_Middle";
        case Data::LynelType::White: return "Enemy_Lynel_Senior";
        case Data::LynelType::Silver: return "Enemy_Lynel_Dark";
        case Data::LynelType::Gold: return "Enemy_Lynel_Gold";
        case Data::LynelType::Count: break;
        }
        return "";
    }

    bool IsLynel(const std::string& actor)
    {
        return actor.compare(0, 12, "Enemy_Lynel_") == 0;
    }

    // The mini-bosses never defeated
    template <typename Visit>
    void EachNever(const std::string& actor, Visit visit)
    {
        if (actor.compare(0, 12, "Enemy_Giant_") == 0)
        {
            for (int i = 0; i < Data::HinoxesCount; ++i)
                if (!Map::m_Hinoxes[i].m_Found && actor == ActorOf(Data::FindBossType(Data::Hinoxes[i].hash, Map::m_LoadMasterMode)))
                    visit({Map::m_Hinoxes[i].m_Position, Data::ObjectType::Hinox, Data::Hinoxes[i].hash, ""});
        }
        else if (actor.compare(0, 12, "Enemy_Golem_") == 0)
        {
            for (int i = 0; i < Data::TalusesCount; ++i)
                if (!Map::m_Taluses[i].m_Found && actor == ActorOf(Data::FindBossType(Data::Taluses[i].hash, Map::m_LoadMasterMode)))
                    visit({Map::m_Taluses[i].m_Position, Data::ObjectType::Talus, Data::Taluses[i].hash, ""});
        }
        else if (actor == "Enemy_Sandworm")
        {
            for (int i = 0; i < Data::MoldugasCount; ++i)
                if (!Map::m_Moldugas[i].m_Found)
                    visit({Map::m_Moldugas[i].m_Position, Data::ObjectType::Molduga, Data::Moldugas[i].hash, ""});
        }
    }

    enum class Now
    {
        There,
        Defeated, // until the next Blood Moon
        Removed,  // by the flag of a quest
        NotYet,   // its flag, or its shrine, has not come
    };

    Now StateOf(const Data::EnemyPlace& place)
    {
        if (place.until != 0 && SavefileIO::IsProgressFlagSet(place.until))
            return Now::Removed;
        if (place.from != 0 && !SavefileIO::IsProgressFlagSet(place.from))
            return Now::NotYet;
        const Data::HiddenShrine* hidden = place.shrine != 0 ? Data::FindHiddenShrine(place.shrine) : nullptr;
        if (hidden != nullptr && hidden->flag != 0 && !SavefileIO::IsProgressFlagSet(hidden->flag))
            return Now::NotYet;
        return SavefileIO::IsProgressFlagSet(place.hash) ? Now::Defeated : Now::There;
    }

    // Every place of an enemy that is of this type at this enemy level, there now or not
    template <typename Visit>
    void EachPlace(const std::string& actor, float level, Visit visit)
    {
        const bool master = Map::m_LoadMasterMode;
        if (IsLynel(actor))
        {
            for (int i = 0; i < Data::LynelsCount; ++i)
                if (!Map::m_Lynels[i].m_Excluded &&
                    actor == ActorOf(Data::LynelTypeAt(Data::Lynels[i], level, master)))
                    visit(Map::m_Lynels[i].m_Position, uint32_t(0), Map::m_Lynels[i].m_Found ? Now::Defeated : Now::There);
            return;
        }
        std::vector<bool> kinds; // those that count for it
        bool any = false;
        for (int i = 0; i < Data::EnemyKindsCount; ++i)
        {
            kinds.push_back(actor == Data::EnemyKinds[i].counter);
            any = any || kinds.back();
        }
        for (int i = 0; i < Data::EnemyPlacesCount && any; ++i)
        {
            const Data::EnemyPlace& place = Data::EnemyPlaces[i];
            if ((place.masterMode && !master) || !kinds[static_cast<size_t>(Data::EnemyKindAt(place, level, master))])
                continue;
            visit(glm::vec2(place.x, -place.z) * MapScale, place.shrine, StateOf(place));
        }
    }

    // The same at the level of the save
    template <typename Visit>
    void EachPlace(const std::string& actor, Visit visit)
    {
        EachPlace(actor, SavefileIO::CurrentState.enemyLevel, visit);
    }

    // The enemy levels after which some type gives way to the next, in order
    std::vector<float> LevelSteps()
    {
        std::vector<float> steps(Data::LynelLevels, Data::LynelLevels + static_cast<int>(Data::LynelType::Silver));
        for (int i = 0; i < Data::EnemyKindsCount; ++i)
            if (Data::EnemyKinds[i].next >= 0)
                steps.push_back(Data::EnemyKinds[i].until);
        std::sort(steps.begin(), steps.end());
        steps.erase(std::unique(steps.begin(), steps.end()), steps.end());
        return steps;
    }

    // A Hinox by its place, for the weapons it has
    uint32_t HinoxAt(const glm::vec2& at)
    {
        for (int i = 0; i < Data::HinoxesCount; ++i)
            if (glm::distance(Map::m_Hinoxes[i].m_Position, at) < 1.0f)
                return Data::Hinoxes[i].hash;
        return 0;
    }

    void SetShrine(MiniBosses::Place& place, uint32_t shrine)
    {
        for (int i = 0; i < Data::ShrineCount; ++i)
            if (Data::Shrines[i].hash == shrine)
            {
                place.at = Map::m_Shrines[i].m_Position;
                place.shrine = Data::Shrines[i].displayName;
            }
        for (int i = 0; i < Data::DLCShrineCount; ++i)
            if (Data::DLCShrines[i].hash == shrine)
            {
                place.at = Map::m_DLCShrines[i].m_Position;
                const ShrineTexts::Entry* const texts = ShrineTexts::Find(shrine);
                place.shrine = texts != nullptr ? texts->name : "DLC shrine";
            }
    }
}

bool MiniBosses::IsMiniBoss(const std::string& actor)
{
    return actor.compare(0, 12, "Enemy_Giant_") == 0 || actor.compare(0, 12, "Enemy_Golem_") == 0 ||
           actor == "Enemy_Sandworm";
}

bool MiniBosses::Has(const std::string& actor)
{
    if (!SavefileIO::LoadedSavefile)
        return false;
    bool has = false;
    EachNever(actor, [&](const Place&) { has = true; });
    if (!has)
        EachPlace(actor, [&](const glm::vec2&, uint32_t, Now now) { has = has || now == Now::There; });
    return has;
}

std::vector<MiniBosses::Place> MiniBosses::Places(const std::string& actor, bool& never)
{
    std::vector<Place> places;
    never = false;
    if (!SavefileIO::LoadedSavefile)
        return places;
    EachNever(actor, [&](const Place& place) { places.push_back(place); });
    never = !places.empty();
    if (never)
        return places;
    const bool hinox = actor.compare(0, 12, "Enemy_Giant_") == 0;
    EachPlace(actor, [&](const glm::vec2& at, uint32_t shrine, Now now) {
        if (now != Now::There)
            return;
        Place place = {at, Data::ObjectType::Hinox, hinox ? HinoxAt(at) : 0, ""};
        if (shrine != 0)
        {
            SetShrine(place, shrine);
            // More than one in the same shrine are one place to go to
            if (std::any_of(places.begin(), places.end(), [&](const Place& other) { return other.shrine == place.shrine; }))
                return;
        }
        places.push_back(place);
    });
    return places;
}

MiniBosses::Status MiniBosses::StatusOf(const std::string& actor, float& level)
{
    level = 0.0f;
    if (Has(actor) || actor == "Enemy_Assassin_Middle") // the Blademasters have no place: they come to Link
        return Status::Now;
    int defeated = 0, removed = 0, notYet = 0;
    EachPlace(actor, [&](const glm::vec2&, uint32_t, Now now) {
        defeated += now == Now::Defeated;
        removed += now == Now::Removed;
        notYet += now == Now::NotYet;
    });
    if (defeated > 0)
        return Status::BloodMoon;
    if (removed > 0) // before the next: a quest that is over leaves some of its enemies waiting for a flag it reset
        return Status::Gone;
    if (notYet > 0)
        return Status::Quest;
    // A type of a series: still to come, or left behind. The level never goes down.
    const float now = SavefileIO::CurrentState.enemyLevel;
    const auto placedAt = [&](float at) {
        bool any = false;
        EachPlace(actor, at, [&](const glm::vec2&, uint32_t, Now state) { any = any || state != Now::Removed; });
        return any;
    };
    for (float step : LevelSteps())
        if (step >= now && placedAt(step + 0.5f))
        {
            level = step;
            return Status::Level;
        }
    if (placedAt(0.0f))
        return Status::Gone;
    for (float step : LevelSteps())
        if (step < now && placedAt(step + 0.5f))
            return Status::Gone;
    return Status::Quest; // the bosses of the story and of the Expansion Pass, which are not on the map
}

std::string MiniBosses::WhyNone(const std::string& actor, int kills)
{
    float level = 0.0f;
    switch (StatusOf(actor, level))
    {
    case Status::Now: return "no fixed place, appears along the roads"; // the Blademasters
    case Status::BloodMoon: return "all defeated, they return with the Blood Moon";
    case Status::Quest:
        // The Blights count twice: in the story, then in the Expansion Pass
        return actor == "Enemy_Golem_Fire_R" || actor == "Enemy_SandwormR" || actor == "Priest_Boss_Normal" ||
                       (kills > 0 && actor.compare(0, 15, "Enemy_SiteBoss_") == 0)
                   ? "not on the map yet, part of a DLC quest"
                   : "not on the map yet, part of a quest";
    case Status::Level: return "appears after enemy level " + std::to_string(static_cast<int>(level));
    case Status::Gone: break;
    }
    bool removed = false;
    EachPlace(actor, [&](const glm::vec2&, uint32_t, Now now) { removed = removed || now == Now::Removed; });
    return removed ? "no longer available, its quest is complete"
                   : "no longer available, replaced by stronger ones";
}
#endif
