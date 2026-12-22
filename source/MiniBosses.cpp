#ifdef BOTW_COMPANION
#include "MiniBosses.h"

#include "BossTypes.h"
#include "Lynels.h"
#include "Map.h"
#include "MapObject.hpp"
#include "SavefileIO.h"

namespace
{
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
        case Data::LynelType::Count: break;
        }
        return "";
    }

    template <typename Visit>
    void EachPlace(const std::string& actor, Visit visit)
    {
        if (!SavefileIO::LoadedSavefile)
            return;
        if (actor.compare(0, 12, "Enemy_Giant_") == 0)
        {
            for (int i = 0; i < Data::HinoxesCount; ++i)
                if (!Map::m_Hinoxes[i].m_Found && actor == ActorOf(Data::FindBossType(Data::Hinoxes[i].hash)))
                    visit(Map::m_Hinoxes[i].m_Position, Data::ObjectType::Hinox, Data::Hinoxes[i].hash);
        }
        else if (actor.compare(0, 12, "Enemy_Golem_") == 0)
        {
            for (int i = 0; i < Data::TalusesCount; ++i)
                if (!Map::m_Taluses[i].m_Found && actor == ActorOf(Data::FindBossType(Data::Taluses[i].hash)))
                    visit(Map::m_Taluses[i].m_Position, Data::ObjectType::Talus, Data::Taluses[i].hash);
        }
        else if (actor == "Enemy_Sandworm")
        {
            for (int i = 0; i < Data::MoldugasCount; ++i)
                if (!Map::m_Moldugas[i].m_Found)
                    visit(Map::m_Moldugas[i].m_Position, Data::ObjectType::Molduga, Data::Moldugas[i].hash);
        }
        else if (MiniBosses::IsLynel(actor) && !Map::m_LoadMasterMode) // there the types are others: not known (ObjectInfo)
        {
            for (int i = 0; i < Data::LynelsCount; ++i)
                if (!Map::m_Lynels[i].m_Excluded && !Map::m_Lynels[i].m_Found &&
                    actor == ActorOf(Data::LynelTypeAt(Data::Lynels[i], SavefileIO::CurrentState.enemyLevel)))
                    visit(Map::m_Lynels[i].m_Position, Data::ObjectType::Lynel, Data::Lynels[i].hash);
        }
    }
}

bool MiniBosses::IsLynel(const std::string& actor)
{
    return actor.compare(0, 12, "Enemy_Lynel_") == 0;
}

int MiniBosses::Count(const std::string& actor)
{
    int count = 0;
    EachPlace(actor, [&](const glm::vec2&, Data::ObjectType, uint32_t) { ++count; });
    return count;
}

std::vector<MiniBosses::Place> MiniBosses::Places(const std::string& actor)
{
    std::vector<Place> places;
    EachPlace(actor, [&](const glm::vec2& at, Data::ObjectType type, uint32_t hash) { places.push_back({at, type, hash}); });
    return places;
}
#endif
