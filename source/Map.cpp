#include "Map.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>
#include <switch.h>

#include "Graphics/BasicVertices.h"
#include "Graphics/LineRenderer.h"
#include "Graphics/Quad.h"
#include "Graphics/ShapeBatch.h"
#include "IconScale.h"
#include "Legend.h"
#include "Dialog.h"
#include "MapObject.hpp"
#include "KorokDialog.h"
#include "ObjectInfo.h"
#include "ImageViewer.h"
#include "MapHd.h"
#include "MapCompletion.h"
#include "ObjectModel.h"
#include "Log.h"
#include "Localization.h"
#include "ShrineFlags.h"
#include "ShrineTexts.h"
#include "ManualProgress.h"
#include "MaterialLayer.h"
#include "MiniBosses.h"
#include "Navigation.h"
#include "ModeChangeDecision.h"
#include "SwitchStyle.h"
#include "Ui.h"

#include "SavefileIO.h"

constexpr float MapScale = 0.25f;

namespace
{
    // "You are here": the position of the last save, and ZR cycling through the nearest missing objects.
    TexturedQuad s_PlayerMarker;
    TexturedQuad s_Crosshair; // zayr7: aim fixed at the screen center
    constexpr int NextMissingCount = 5;
    bool s_NextMissingActive = false;
    std::vector<int> s_NextMissingList; // indices into CollectObjects(), nearest first
    glm::vec2 s_NextMissingOrigin(0.0f);
    glm::vec2 s_NextMissingTarget(0.0f);
    int s_NextMissingRank = 0; // 0-based position in s_NextMissingList
#ifdef BOTW_COMPANION
    // 0.2.5: the icons drawn over the one A opened, that one first. Left/Right on its card step through them, the
    // header says "1 of 3". ZL/ZR (the nearest missing ones) left the companion, unused.
    struct StackMember
    {
        Data::ObjectType type;
        uint32_t hash;
        glm::vec2 position;
    };
    // 0.2.17: a trip from a tab (A on Armor, Reserve and EXP): B goes back, with the camera and the zoom of before
    struct
    {
        bool on = false;
        bool back = false; // B was pressed
        glm::vec2 camera;
        float zoom = 1.0f;
    } s_Trip;
    // The card opened with a place of the layer, not by hand: B does not stop at it
    StackMember s_PlaceCard;
    bool s_HasPlaceCard = false;
    bool IsOpenCard(const StackMember& member);

    std::vector<StackMember> s_Stack;
    int s_StackRank = 0;
    // Icons closer than this on the screen, in texture pixels of an icon (most are 64), cover each other.
    constexpr float StackTexturePixels = 40.0f;
#endif

    // The map itself: 3000 x 2500 units centred on the origin.
    constexpr float MapHalfWidth = 1500.0f;
    constexpr float MapHalfHeight = 1250.0f;
    constexpr float MinZoom = 0.2f;
    constexpr float MaxZoom = 10.0f;

    int s_DpadHeldFrames = 0;

    bool HasPlayerPosition()
    {
        return SavefileIO::LoadedSavefile && SavefileIO::CurrentState.hasPlayerPosition;
    }

    glm::vec2 PlayerMapPosition()
    {
        return glm::vec2(SavefileIO::CurrentState.playerX, -SavefileIO::CurrentState.playerZ) * MapScale;
    }

    bool ModalDialogOpen()
    {
        return Map::m_NoSavefileDialog->m_IsOpen || Map::m_GameRunningDialog->m_IsOpen;
    }

    // The legend or a card covers the left of the screen.
    bool LeftPanelOpen()
    {
        return Map::m_Legend->m_IsOpen || Map::m_KorokDialog->m_IsOpen || Map::m_ObjectInfo->m_IsOpen;
    }

    void UpdateViewMatrix()
    {
        Map::m_ViewMatrix = glm::mat4(1.0f); // Reset (important)
        Map::m_ViewMatrix = glm::translate(Map::m_ViewMatrix, glm::vec3(Map::m_ViewShift, 0.0f, 0.0f));
        Map::m_ViewMatrix = glm::scale(Map::m_ViewMatrix, glm::vec3(Map::m_Zoom, Map::m_Zoom, 0.0f));
        Map::m_ViewMatrix = glm::translate(Map::m_ViewMatrix, glm::vec3(-Map::m_CameraPosition, 1.0));
    }

    void ClampCamera()
    {
        Map::m_CameraPosition.x = std::max(-MapHalfWidth, std::min(MapHalfWidth, Map::m_CameraPosition.x));
        Map::m_CameraPosition.y = std::max(-MapHalfHeight, std::min(MapHalfHeight, Map::m_CameraPosition.y));
        Map::m_Zoom = std::max(MinZoom, std::min(MaxZoom, Map::m_Zoom));
    }
}

namespace
{
    ManualProgress::Context CurrentProgressContext()
    {
        ManualProgress::Context context;
        context.profileId1 = SavefileIO::AccountUid1;
        context.profileId2 = SavefileIO::AccountUid2;
        context.masterMode = Map::m_LoadMasterMode;
        return context;
    }

    // A save read with the game closed and the flags of the running game are the truth. A save backup
    // (game running, memory not readable) may be old: only then the marks made by hand count.
    bool ProgressIsCurrent()
    {
        return !SavefileIO::GameIsRunning || SavefileIO::LiveSynced;
    }

    bool CanMarkByHand()
    {
        return !ProgressIsCurrent() && ManualProgress::CanPersist();
    }

    // Not the quests, which have more than one state, nor the Lynels, which the Blood Moon brings back.
    bool MarkedByHand(Data::ObjectType type)
    {
        return type != Data::ObjectType::Quest && type != Data::ObjectType::Lynel;
    }

    bool ResolveFound(Data::ObjectType type, uint32_t hash, bool foundInSave, bool& manualProgressChanged)
    {
        const ManualProgress::Context context = CurrentProgressContext();
        if (foundInSave)
        {
            if (ProgressIsCurrent())
            {
                manualProgressChanged = ManualProgress::ConfirmFromSave(context, type, hash) || manualProgressChanged;
            }
            return true;
        }
        return !ProgressIsCurrent() && ManualProgress::IsMarkedFound(context, type, hash);
    }

    // Map position of the object whose card is open.
    bool SelectedObjectPosition(glm::vec2& position)
    {
        if (Map::m_KorokDialog != nullptr && Map::m_KorokDialog->m_IsOpen &&
            Map::m_KorokDialog->m_KorokIndex >= 0 && Map::m_KorokDialog->m_KorokIndex < Data::KoroksCount)
        {
            position = Map::m_Koroks[Map::m_KorokDialog->m_KorokIndex].m_Position;
            return true;
        }
        if (Map::m_ObjectInfo != nullptr && Map::m_ObjectInfo->m_IsOpen)
        {
            position = Map::m_ObjectInfo->GetMapPosition();
            return true;
        }
        return false;
    }

    // Every object on the map, in a fixed order, with what its card needs.
    struct MapEntry
    {
        Data::ObjectType type;
        uint32_t hash;
        glm::vec2 position;
        const std::string* name;
        bool* found;
        bool pending; // a discovered shrine with something left still counts as missing
        bool visible; // its category is on in the legend
        int korokIndex;
        const Data::Chest* chest; // for a chest
        const QuestMap::Entry* quest; // for a quest
    };

    void CollectObjects(std::vector<MapEntry>& entries)
    {
        static const std::string noName;
        entries.clear();
        entries.reserve(Data::KoroksCount + Data::ShrineCount + Data::DLCShrineCount + Data::HinoxesCount +
                        Data::TalusesCount + Data::MoldugasCount + Data::ArmorChestsCount +
                        Data::WeaponChestsCount + Data::MaterialChestsCount + Data::WallsCount +
                        Map::m_CampChests.size() + Data::LynelsCount +
                        Data::LocationsCount + QuestMap::Entries().size());
        const auto add = [&](Data::ObjectType type, uint32_t hash, const glm::vec2& position, const std::string& name,
                             bool* found, bool pending = false, int korokIndex = -1, const Data::Chest* chest = nullptr,
                             const QuestMap::Entry* quest = nullptr)
        {
            bool visible = Map::m_Legend->m_Show[ObjectModel::GetMetadata(type).legendButtonIndex];
            if (type == Data::ObjectType::DLCShrine)
                visible = visible && SavefileIO::DlcShrinesAppear();
            entries.push_back({type, hash, position, &name, found, pending, visible, korokIndex, chest, quest});
        };

        for (int i = 0; i < Data::KoroksCount; ++i)
            add(Data::ObjectType::Korok, Data::Koroks[i].hash, Map::m_Koroks[i].m_Position, noName, &Map::m_Koroks[i].m_Found, false, i);
        for (int i = 0; i < Data::ShrineCount; ++i)
            add(Data::ObjectType::Shrine, Data::Shrines[i].hash, Map::m_Shrines[i].m_Position, Data::Shrines[i].displayName,
                &Map::m_Shrines[i].m_Found, Map::m_Shrines[i].m_Pending);
        for (int i = 0; i < Data::DLCShrineCount; ++i)
        {
            // Their names come from shrines.txt (the companion's); without it they have none
            const ShrineTexts::Entry* texts = ShrineTexts::Find(Data::DLCShrines[i].hash);
            add(Data::ObjectType::DLCShrine, Data::DLCShrines[i].hash, Map::m_DLCShrines[i].m_Position,
                texts != nullptr ? texts->name : noName, &Map::m_DLCShrines[i].m_Found, Map::m_DLCShrines[i].m_Pending);
        }
        for (int i = 0; i < Data::HinoxesCount; ++i)
            add(Data::ObjectType::Hinox, Data::Hinoxes[i].hash, Map::m_Hinoxes[i].m_Position, noName, &Map::m_Hinoxes[i].m_Found);
        for (int i = 0; i < Data::TalusesCount; ++i)
            add(Data::ObjectType::Talus, Data::Taluses[i].hash, Map::m_Taluses[i].m_Position, noName, &Map::m_Taluses[i].m_Found);
        for (int i = 0; i < Data::MoldugasCount; ++i)
            add(Data::ObjectType::Molduga, Data::Moldugas[i].hash, Map::m_Moldugas[i].m_Position, noName, &Map::m_Moldugas[i].m_Found);
        for (int i = 0; i < Data::LocationsCount; ++i)
            add(Data::ObjectType::Location, Data::Locations[i].hash, Map::m_Locations[i].m_Position,
                Data::Locations[i].displayName, &Map::m_Locations[i].m_Found);
        for (int i = 0; i < Map::TowerCount; ++i)
            if (Map::m_TowerLocations[i])
                add(Data::ObjectType::Tower, Map::m_TowerLocations[i]->hash, Map::m_Towers[i].m_Position,
                    Map::m_TowerLocations[i]->displayName, &Map::m_Towers[i].m_Found);
        for (int i = 0; i < Map::FairyCount; ++i)
            if (Map::m_FairyLocations[i])
                add(Data::ObjectType::GreatFairy, Map::m_FairyLocations[i]->hash, Map::m_Fairies[i].m_Position,
                    Map::m_FairyLocations[i]->displayName, &Map::m_Fairies[i].m_Found);
        // The Lynels of this game (of those in the same place, the one there now)
        for (int i = 0; i < Data::LynelsCount; ++i)
            if (!Map::m_Lynels[i].m_Excluded)
                add(Data::ObjectType::Lynel, Data::Lynels[i].hash, Map::m_Lynels[i].m_Position, noName, &Map::m_Lynels[i].m_Found);
        // The special chests; only those that exist in this game (mode and DLC)
        const auto addChests = [&](auto* objects, const Data::Chest* chests, int count)
        {
            for (int i = 0; i < count; ++i)
                if (!objects[i].m_Excluded)
                    add(Data::ObjectType::SpecialChest, chests[i].hash, objects[i].m_Position, noName, &objects[i].m_Found,
                        false, -1, &chests[i]);
        };
        addChests(Map::m_ArmorChests, Data::ArmorChests, Data::ArmorChestsCount);
        addChests(Map::m_WeaponChests, Data::WeaponChests, Data::WeaponChestsCount);
        addChests(Map::m_MaterialChests, Data::MaterialChests, Data::MaterialChestsCount);
        // The enemy camps, after the special chests: the four that are in both are picked as what they hold
        for (size_t i = 0; i < Map::m_CampChests.size(); ++i)
            if (!Map::m_Camps[i].m_Excluded)
                add(Data::ObjectType::EnemyCamp, Map::m_CampChests[i]->hash, Map::m_Camps[i].m_Position, noName,
                    &Map::m_Camps[i].m_Found, false, -1, Map::m_CampChests[i]);
        for (int i = 0; i < Data::WallsCount; ++i)
            add(Data::ObjectType::BreakableWall, Data::Walls[i].hash, Map::m_Walls[i].m_Position, noName, &Map::m_Walls[i].m_Found);
        // The quests, in whichever of the two lists shows each one
        const std::vector<QuestMap::Entry>& quests = QuestMap::Entries();
        for (size_t i = 0; i < quests.size(); ++i)
        {
            const bool now = !Map::m_Quests[i].m_Excluded;
            if (!now && Map::m_LaterQuests[i].m_Excluded)
                continue;
            add(Data::ObjectType::Quest, quests[i].startHash, Map::m_Quests[i].m_Position, quests[i].name,
                now ? &Map::m_Quests[i].m_Found : &Map::m_LaterQuests[i].m_Found, false, -1, nullptr, &quests[i]);
        }
        // The quests in progress: each marker of the current step, shown by a category of their own
        const bool activeShown = Map::m_Legend->m_Show[IconButton::ButtonTypes::ActiveQuests];
        for (size_t i = 0; i < quests.size(); ++i)
            for (int k = 0; k < QuestMap::MaxMarkers; ++k)
            {
                MapObject<Data::QuestActiveIcon>& active = Map::m_ActiveQuests[i * QuestMap::MaxMarkers + k];
                if (active.m_Excluded)
                    continue;
                add(Data::ObjectType::Quest, quests[i].startHash, active.m_Position, quests[i].name, &active.m_Found,
                    false, -1, nullptr, &quests[i]);
                entries.back().visible = activeShown;
            }
    }

    // The object A would open at this map position: the nearest one shown, within 60 pixels. -1 for none.
    int ObjectAt(const std::vector<MapEntry>& entries, const glm::vec2& mapPosition)
    {
        const float radius = 60.0f / Map::m_Zoom;
        const float maxDistanceSquared = radius * radius;
        int best = -1;
        float bestDistanceSquared = 0.0f;
        for (int i = 0; i < static_cast<int>(entries.size()); ++i)
        {
            const MapEntry& entry = entries[i];
            if (!entry.visible || !Map::m_Legend->ShouldShow(*entry.found && !entry.pending))
                continue;
            const float distanceSquared = glm::dot(entry.position - mapPosition, entry.position - mapPosition);
            if (distanceSquared <= maxDistanceSquared && (best < 0 || distanceSquared < bestDistanceSquared))
            {
                best = i;
                bestDistanceSquared = distanceSquared;
            }
        }
        return best;
    }

    // Opens the Korok hint or the object card.
    void OpenObject(const MapEntry& entry)
    {
        Map::CloseInfoPanels();
        if (entry.type == Data::ObjectType::Korok)
        {
            Map::m_KorokDialog->SetSeed(Map::m_Koroks[entry.korokIndex].m_ObjectData->zeldaDungeonId, entry.korokIndex);
            Map::m_KorokDialog->SetOpen(true);
            return;
        }
        Map::m_ObjectInfo->SetObject(entry.type, entry.hash, entry.position, *entry.name, entry.found, entry.chest,
                                     entry.quest);
        Map::m_ObjectInfo->SetOpen(true);
    }

#ifdef BOTW_COMPANION
    // The card of the object at the place the map went to, whether or not the legend shows its icon (0.2.17).
    void OpenPlaceCard()
    {
        s_HasPlaceCard = false;
        const MaterialLayer::Place* const place = MaterialLayer::CurrentPlace();
        if (place == nullptr)
            return;
        Map::CloseInfoPanels();
        s_Stack.clear();
        // An enemy's panel says enough, and with no card beside it the place is in the middle of the screen (0.2.18)
        if (place->hash == 0 || !MaterialLayer::OverMap())
            return;
        std::vector<MapEntry> entries;
        CollectObjects(entries);
        const MapEntry* best = nullptr; // a quest can have more than one place
        for (const MapEntry& entry : entries)
            if (static_cast<int>(entry.type) == place->type && entry.hash == place->hash &&
                (best == nullptr || glm::distance(entry.position, place->at) < glm::distance(best->position, place->at)))
                best = &entry;
        if (best == nullptr)
            return;
        s_PlaceCard = {best->type, best->hash, best->position};
        s_HasPlaceCard = true;
        OpenObject(*best);
        // No panel beside this card: it says what is there, not what it was opened for
        Ui::Toast(MaterialLayer::PlaceName());
    }
#endif

#ifdef COMPANION_LOG_CARDS
    // Every card of the map in each of its states, once, drawn into a frame and thrown away: how tall its content is
    // (CARD and KOROK, in units of the virtual screen from the top of the panel), against the room down to the
    // coordinates (CARDROOM). For the cards of item 5, stage 2 (03/12).
    void MeasureCards()
    {
        using Data::ObjectType;
        const float top = Ui::Top();
        const float limit = Ui::CardContentLimit();
        printf("CARDROOM\t%.1f\t%.1f\t%.1f\n", top, limit, top - limit);
        static const std::string noName;
        bool found = false;
        // CARD_SHOW="<variant>|<name>" (as CARD and KOROK print them): that card stays open afterwards, for screenshots
        const char* showEnv = getenv("CARD_SHOW");
        const std::string show = showEnv != nullptr ? showEnv : "";
        static bool showFound = false;
        struct Shown
        {
            bool set = false;
            ObjectType type;
            uint32_t hash;
            std::string name;
            const Data::Chest* chest;
            const QuestMap::Entry* quest;
            bool found;
            int step;
            bool noMarker;
        } shown;
        const auto card = [&](ObjectType type, uint32_t hash, const std::string& name, const Data::Chest* chest,
                              const QuestMap::Entry* quest, const char* variant)
        {
            Map::m_ObjectInfo->SetObject(type, hash, glm::vec2(0.0f), name, &found, chest, quest);
            Map::m_ObjectInfo->m_IsOpen = true;
            Map::m_ObjectInfo->Render();
            const std::string label = quest != nullptr ? quest->name
                : chest != nullptr && chest->item < Data::ChestItemNamesCount ? std::string(Data::ChestItemNames[chest->item])
                : name;
            printf("CARD\t%d\t%s\t%.1f\t%08x\t%s\n", static_cast<int>(type), variant,
                   top - Map::m_ObjectInfo->m_LastBottom, hash, label.c_str());
            if (!shown.set && (show == std::string(variant) + "|" + label ||
                               show == std::string(variant) + "|" + label + "|" + std::to_string(static_cast<int>(type))))
                shown = {true, type, hash, name, chest, quest, found, ObjectInfo::s_ForceStep, ObjectInfo::s_ForceNoMarker};
            Map::m_Font.BeginBatch();
        };
        const auto both = [&](ObjectType type, uint32_t hash, const std::string& name, const Data::Chest* chest = nullptr)
        {
            found = false;
            card(type, hash, name, chest, nullptr, "missing");
            found = true;
            card(type, hash, name, chest, nullptr, "done");
        };
        ObjectInfo::s_ForceNote = true;
        for (int i = 0; i < Data::ShrineCount; ++i)
            both(ObjectType::Shrine, Data::Shrines[i].hash, Data::Shrines[i].displayName);
        for (int i = 0; i < Data::DLCShrineCount; ++i)
        {
            const ShrineTexts::Entry* texts = ShrineTexts::Find(Data::DLCShrines[i].hash);
            both(ObjectType::DLCShrine, Data::DLCShrines[i].hash, texts != nullptr ? texts->name : noName);
        }
        for (int i = 0; i < Data::HinoxesCount; ++i)
            both(ObjectType::Hinox, Data::Hinoxes[i].hash, noName);
        for (int i = 0; i < Data::TalusesCount; ++i)
            both(ObjectType::Talus, Data::Taluses[i].hash, noName);
        for (int i = 0; i < Data::MoldugasCount; ++i)
            both(ObjectType::Molduga, Data::Moldugas[i].hash, noName);
        for (int i = 0; i < Data::LocationsCount; ++i)
            both(ObjectType::Location, Data::Locations[i].hash, Data::Locations[i].displayName);
        for (int i = 0; i < Map::TowerCount; ++i)
            if (Map::m_TowerLocations[i])
                both(ObjectType::Tower, Map::m_TowerLocations[i]->hash, Map::m_TowerLocations[i]->displayName);
        for (int i = 0; i < Map::FairyCount; ++i)
            if (Map::m_FairyLocations[i])
                both(ObjectType::GreatFairy, Map::m_FairyLocations[i]->hash, Map::m_FairyLocations[i]->displayName);
        for (int i = 0; i < Data::LynelsCount; ++i)
            both(ObjectType::Lynel, Data::Lynels[i].hash, noName);
        const auto chests = [&](const Data::Chest* table, int count)
        {
            for (int i = 0; i < count; ++i)
                both(ObjectType::SpecialChest, table[i].hash, noName, &table[i]);
        };
        chests(Data::ArmorChests, Data::ArmorChestsCount);
        chests(Data::WeaponChests, Data::WeaponChestsCount);
        chests(Data::MaterialChests, Data::MaterialChestsCount);
        for (size_t i = 0; i < Map::m_CampChests.size(); ++i)
            both(ObjectType::EnemyCamp, Map::m_CampChests[i]->hash, noName, Map::m_CampChests[i]);
        for (int i = 0; i < Data::WallsCount; ++i)
            both(ObjectType::BreakableWall, Data::Walls[i].hash, noName);
        found = false;
        for (const QuestMap::Entry& quest : QuestMap::Entries())
        {
            ObjectInfo::s_ForceStep = -1;
            card(ObjectType::Quest, quest.startHash, quest.name, nullptr, &quest, "nottaken");
            for (size_t k = 0; k < quest.steps.size(); ++k)
            {
                ObjectInfo::s_ForceStep = static_cast<int>(k);
                ObjectInfo::s_ForceNoMarker = false;
                const std::string marker = "step" + std::to_string(k);
                card(ObjectType::Quest, quest.startHash, quest.name, nullptr, &quest, marker.c_str());
                ObjectInfo::s_ForceNoMarker = true;
                const std::string noMarker = "step" + std::to_string(k) + "-nomarker";
                card(ObjectType::Quest, quest.startHash, quest.name, nullptr, &quest, noMarker.c_str());
            }
        }
        ObjectInfo::s_ForceStep = -99;
        ObjectInfo::s_ForceNoMarker = false;
        ObjectInfo::s_ForceNote = false;
        Map::m_ObjectInfo->m_IsOpen = false;

        for (int i = 0; i < Data::KoroksCount; ++i)
        {
            Map::m_KorokDialog->SetSeed(Map::m_Koroks[i].m_ObjectData->zeldaDungeonId, i);
            Map::m_KorokDialog->m_IsOpen = true;
            for (int f = 0; f < 2; ++f)
            {
                KorokDialog::s_ForceFound = f;
                Map::m_KorokDialog->Render();
                printf("KOROK\t%d\t%s\t%.1f\t%.1f\t%s\n", Map::m_KorokDialog->m_Seed, f ? "done" : "missing",
                       top - Map::m_KorokDialog->m_LastBottom, Map::m_KorokDialog->m_LastImageHeight,
                       Map::m_KorokDialog->m_Text.c_str());
                Map::m_Font.BeginBatch();
            }
        }
        KorokDialog::s_ForceFound = -1;
        Map::m_KorokDialog->m_IsOpen = false;
        fflush(stdout);

        if (shown.set)
        {
            showFound = shown.found;
            Map::m_ObjectInfo->SetObject(shown.type, shown.hash, Map::m_CameraPosition, shown.name, &showFound, shown.chest,
                                         shown.quest);
            ObjectInfo::s_ForceStep = shown.quest != nullptr ? shown.step : -99;
            ObjectInfo::s_ForceNoMarker = shown.noMarker;
            ObjectInfo::s_ForceNote = true;
            Map::m_ObjectInfo->SetOpen(true);
        }
        else if (show.size() > 2 && show.find("|#") != std::string::npos)
        {
            const std::string variant = show.substr(0, show.find('|'));
            const int seed = atoi(show.c_str() + show.find("|#") + 2);
            for (int i = 0; i < Data::KoroksCount; ++i)
                if (Map::m_Koroks[i].m_ObjectData->zeldaDungeonId == seed)
                {
                    Map::m_KorokDialog->SetSeed(seed, i);
                    KorokDialog::s_ForceFound = variant == "done" ? 1 : 0;
                    Map::m_KorokDialog->SetOpen(true);
                    break;
                }
        }
    }
#endif

    // A ring that breathes around the object whose card is open.
    // The Hero's Path: a line of one width on the screen at every zoom, over the map and under the icons. Points
    // closer than a pixel and a half to the last one drawn are skipped (the overview has tens of thousands), and only
    // the stretches near the view are drawn.
    LineRenderer* s_HeroPathLines = nullptr;
    constexpr float HeroPathPixels = 2.5f;
    const glm::vec4 HeroPathColor(0.34f, 1.0f, 0.71f, 0.85f);

    void RenderHeroPath()
    {
        const HeroPath::Path& path = SavefileIO::GetHeroPath();
        if (path.segments.empty() || s_HeroPathLines == nullptr)
            return;
        const float width = HeroPathPixels / Map::m_Zoom;
        const float minStep = 1.5f / Map::m_Zoom;
        const float margin = 4.0f / Map::m_Zoom;
        constexpr float MapScale = 0.25f;
        for (const HeroPath::Segment& segment : path.segments)
        {
            const size_t count = segment.points.size();
            glm::vec2 last(segment.points[0].x * MapScale, -segment.points[0].z * MapScale);
            for (size_t i = 1; i < count; ++i)
            {
                const glm::vec2 point(segment.points[i].x * MapScale, -segment.points[i].z * MapScale);
                if (i + 1 < count && glm::distance(point, last) < minStep)
                    continue;
                if (Map::IsInView(last, margin) || Map::IsInView(point, margin))
                {
                    if (s_HeroPathLines->IsFull())
                        s_HeroPathLines->RenderLines(Map::m_ProjectionMatrix, Map::m_ViewMatrix);
                    s_HeroPathLines->AddSegment(last, point, width, HeroPathColor);
                }
                last = point;
            }
        }
        s_HeroPathLines->RenderLines(Map::m_ProjectionMatrix, Map::m_ViewMatrix);
    }

#ifdef BOTW_COMPANION
    void OpenPlaceCard();

    // The map glides to the material's place; with a source just chosen, at a zoom that shows what is around it.
    void GoToMaterial(bool newSource)
    {
        if (newSource)
        {
            Map::m_Zoom = MaterialLayer::ZoomFor(Map::m_Zoom);
            MaterialLayer::Locate();
        }
        Map::m_TargetCameraPosition = MaterialLayer::Target();
        Map::m_CursorPosition = Map::m_TargetCameraPosition;
        Map::m_HasTargetCameraPosition = true;
        Map::m_CursorFollowsTarget = true;
        OpenPlaceCard();
    }

    void BeginTrip()
    {
        s_Trip.on = true;
        s_Trip.back = false;
        s_Trip.camera = Map::m_CameraPosition;
        s_Trip.zoom = Map::m_Zoom;
    }

    void EndTrip()
    {
        MaterialLayer::Close();
        Map::CloseInfoPanels();
        s_HasPlaceCard = false;
        Map::m_CameraPosition = Map::m_CursorPosition = s_Trip.camera;
        Map::m_Zoom = s_Trip.zoom;
        Map::m_HasTargetCameraPosition = false;
        Map::m_CursorFollowsTarget = false;
        s_Trip.on = false;
        s_Trip.back = true;
    }
#endif

    void RenderPlayer()
    {
        if (!HasPlayerPosition() || !s_PlayerMarker.m_Texture)
            return;
        s_PlayerMarker.m_Position = Map::MapToScreen(PlayerMapPosition());
        s_PlayerMarker.Render();
    }

    // What only Master Mode has, among what the legend shows: 34 of its chests and one Lynel (0.2.20)
    void RenderMasterModeMarks()
    {
        if (!Map::m_LoadMasterMode)
            return;
        const auto mark = [&](const auto& object, const Texture2D* texture, float unitsPerPixel)
        {
            if (object.m_Excluded || !Map::m_Legend->ShouldShow(object.m_Found) || !Map::IsInView(object.m_Position, 30.0f))
                return;
            const float half = static_cast<float>(texture->m_Width) * unitsPerPixel * Map::m_Zoom * 0.5f;
            const glm::vec2 center = Map::MapToScreen(object.m_Position);
            SwitchStyle::MasterMark(Ui::Shapes(), center + glm::vec2(half * 0.85f, half * 0.85f),
                                    std::min(11.0f, std::max(6.0f, half * 0.55f)));
        };
        const auto markChests = [&](const auto* objects, const Data::Chest* chests, int count)
        {
            for (int i = 0; i < count; i++)
                if (chests[i].flags & Data::ChestMasterModeOnly)
                    mark(objects[i], objects[i].m_Texture, objects[i].m_Scale * objects[i].m_SizeFactor);
        };
        if (Map::m_Legend->m_Show[IconButton::ButtonTypes::RareChests])
        {
            markChests(Map::m_ArmorChests, Data::ArmorChests, Data::ArmorChestsCount);
            markChests(Map::m_WeaponChests, Data::WeaponChests, Data::WeaponChestsCount);
            markChests(Map::m_MaterialChests, Data::MaterialChests, Data::MaterialChestsCount);
        }
        if (Map::m_Legend->m_Show[IconButton::ButtonTypes::Lynels])
            for (int i = 0; i < Data::LynelsCount; i++)
                if (Data::Lynels[i].masterMode)
                    mark(Map::m_Lynels[i], Map::m_Lynels[i].m_Texture, Map::m_Lynels[i].m_Scale * Map::m_Lynels[i].m_SizeFactor);
        Ui::FlushShapes(Map::m_ProjectionMatrix);
    }

    void RenderSelectedObjectHighlight()
    {
        glm::vec2 position;
        if (!SelectedObjectPosition(position) || !Map::IsInView(position, 30.0f))
            return;

        const glm::vec2 center = Map::MapToScreen(position);
#ifdef COMPANION_LOG_CARDS
        const float pulse = 0.0f; // still, for the simulator to compare pictures
#else
        const float pulse = std::sin(static_cast<float>(Ui::Frame()) * 0.09f);
#endif
        const float radius = 23.0f + pulse * 3.0f;
        Ui::Shapes().AddRing(center, radius + 2.0f, radius + 7.0f, glm::vec4(Ui::Colors::Accent, 0.22f));
        Ui::Shapes().AddRing(center, radius - 1.5f, radius + 1.5f, glm::vec4(Ui::Colors::Accent, 1.0f));
        Ui::FlushShapes(Map::m_ProjectionMatrix); // on the map, which the zoom of the interface does not change
    }

    // Whether a chest is in one of the three groups of the legend, and not only counted.
    bool IsSpecialChest(const Data::Chest& chest)
    {
        return &chest < Data::Chests || &chest >= Data::Chests + Data::ChestsCount;
    }

    int CountFound()
    {
        int found = 0;
        for (int i = 0; i < Data::KoroksCount; ++i) found += Map::m_Koroks[i].m_Found;
        for (int i = 0; i < Data::ShrineCount; ++i) found += Map::m_Shrines[i].m_Found;
        for (int i = 0; i < Data::DLCShrineCount; ++i) found += Map::m_DLCShrines[i].m_Found;
        for (int i = 0; i < Data::HinoxesCount; ++i) found += Map::m_Hinoxes[i].m_Found;
        for (int i = 0; i < Data::TalusesCount; ++i) found += Map::m_Taluses[i].m_Found;
        for (int i = 0; i < Data::MoldugasCount; ++i) found += Map::m_Moldugas[i].m_Found;
        for (int i = 0; i < Data::LocationsCount; ++i) found += Map::m_Locations[i].m_Found;
        for (int i = 0; i < Data::ArmorChestsCount; ++i) found += Map::m_ArmorChests[i].m_Found;
        for (int i = 0; i < Data::WeaponChestsCount; ++i) found += Map::m_WeaponChests[i].m_Found;
        for (int i = 0; i < Data::MaterialChestsCount; ++i) found += Map::m_MaterialChests[i].m_Found;
        for (int i = 0; i < Data::WallsCount; ++i) found += Map::m_Walls[i].m_Found;
        for (size_t i = 0; i < Map::m_CampChests.size(); ++i)
            if (!IsSpecialChest(*Map::m_CampChests[i])) // those are counted above
                found += Map::m_Camps[i].m_Found;
        return found;
    }

    int MapEntriesFound()
    {
        int found = 0;
        for (int i = 0; i < Data::KoroksCount; ++i) found += Map::m_Koroks[i].m_Found;
        for (int i = 0; i < Data::ShrineCount; ++i) found += Map::m_Shrines[i].m_Found;
        for (int i = 0; i < Data::LocationsCount; ++i) found += Map::m_Locations[i].m_Found;
        return found;
    }

    // What each button does right now, for the bar at the bottom. `context` goes on its left.
    void BuildHints(std::vector<Ui::Hint>& hints, std::string& context)
    {
        using Localization::Text;
        const auto add = [&](const char* buttons, Text label, int keep = 1)
        {
#ifdef BOTW_COMPANION
            // A and B stay the longest when there is no room for every hint (0.2.8: A went first)
            if (std::string(buttons) == "A" || std::string(buttons) == "B")
                keep = std::max(keep, 2);
#endif
            hints.push_back({buttons, Localization::Get(label), keep});
        };

        if (Map::m_ImageViewer->IsOpen())
        {
            add("B", Text::HintBack);
            add("+", Text::HintExit); // it leaves the app here too (0.2.19)
            return;
        }
        if (ModalDialogOpen())
        {
            add("A", (Map::m_NoSavefileDialog->m_IsOpen ? Map::m_NoSavefileDialog : Map::m_GameRunningDialog)->Action());
            add("+", Text::HintExit);
            return;
        }
        if (!SavefileIO::LoadedSavefile)
        {
            add("+", Text::HintExit);
            return;
        }

        const bool korokCard = Map::m_KorokDialog->m_IsOpen;
        const bool objectCard = Map::m_ObjectInfo->m_IsOpen;
#ifdef BOTW_COMPANION
        const bool pins = MaterialLayer::Active() && MaterialLayer::OverMap();
#endif
        if (Map::m_Legend->m_IsOpen)
        {
#ifdef BOTW_COMPANION
            add("Up/Down", Text::HintMove, 0);
#endif
            add("A", Text::HintShowHide);
#ifdef BOTW_COMPANION
            if (HasPlayerPosition())
                add("Y", Text::HintLink);
            add("ZR", Text::HeroPath);
            add("B X", Text::HintClose, 2);
#else
            add("B", Text::HintClose);
#endif
        }
#ifdef BOTW_COMPANION
        else if (MaterialLayer::Active() && !pins)
        {
            if (MaterialLayer::HasStops())
                add("A", MaterialLayer::ShowsAreas() ? Text::HintNextArea : Text::HintNext);
            if (MaterialLayer::SourceCount() > 1)
                add("ZL ZR", MaterialLayer::ShowsPlaces() ? Text::HintType : Text::HintSource, 2);
            if (HasPlayerPosition())
                add("Y", Text::HintLink);
            add("B", s_Trip.on ? Text::HintBack : Text::HintFullMap);
            add("X", s_Trip.on ? Text::HintFullMap : Text::HintLegend);
        }
#endif
        else if (korokCard || objectCard)
        {
            if (korokCard && Map::m_KorokDialog->HasImage())
                add("A", Text::HintPhoto);
            const bool found = korokCard ? Map::m_Koroks[Map::m_KorokDialog->m_KorokIndex].m_Found
                                         : (Map::m_ObjectInfo->m_Found && *Map::m_ObjectInfo->m_Found);
            if (CanMarkByHand() && !found && !(objectCard && !MarkedByHand(Map::m_ObjectInfo->m_Type)))
                add("Y", Text::HintMarkFound);
#ifdef BOTW_COMPANION
            if (!Map::NearestRankText().empty())
                add("Left/Right", Text::HintOthersHere);
            if (pins && MaterialLayer::SourceCount() > 1)
                add("ZL ZR", Text::HintNextPlace, 2);
#else
            add("ZL ZR", Text::HintPreviousNext);
#endif
            add("B", Text::HintBack);
            add("X", Text::HintLegend);
        }
        else
        {
            // The object under the aim, which A opens
            static std::vector<MapEntry> entries;
            CollectObjects(entries);
            const int hovered = ObjectAt(entries, Map::m_CameraPosition);
            if (hovered >= 0)
            {
                const MapEntry& entry = entries[hovered];
                context = !entry.name->empty() ? *entry.name
                        : entry.type == Data::ObjectType::Korok ? Localization::Get(Text::KorokSeed)
                                                                : Localization::GetObjectTypeName(entry.type);
                add("A", Text::HintOpen);
            }
#ifdef BOTW_COMPANION
            else
                add("A", Text::HintNearestMissing); // "At aim" until 0.2.18: it goes to it wherever it is
            if (HasPlayerPosition())
                add("Y", Text::HintLink);
            if (!pins)
                add("ZR", Text::HeroPath);
            else if (MaterialLayer::SourceCount() > 1)
                add("ZL ZR", Text::HintNextPlace, 2);
            if (pins && s_Trip.on)
                add("B", Text::HintBack);
#else
            add("ZL ZR", Text::HintNearest);
            add("R", Text::HintAtAim);
            if (HasPlayerPosition())
                add("L", Text::HintLink);
            if (SavefileIO::MasterModeFileExists && SavefileIO::MostRecentNormalModeFile != -1)
                add("Y", Map::m_LoadMasterMode ? Text::HintNormalMode : Text::HintMasterMode);
#endif
            add("X", Text::HintLegend);
        }
        if (SavefileIO::GameIsRunning)
            add("-", Text::HintSync);
#ifdef BOTW_COMPANION
        add("LS", Text::HintResetZoom, 0);
#endif
#ifdef BOTW_COMPANION
        add("L R", Text::HintSection);
#endif
        add("+", Text::HintExit);
    }

    // Chips at the top, the toast and the bar at the bottom. Text goes to the font batch.
    void DrawHud()
    {
        if (SavefileIO::LoadedSavefile && !Map::m_ImageViewer->IsOpen())
        {
            glm::vec3 dotColor;
            bool hasDot = false;
            const std::string source = Map::SourceText(dotColor, hasDot);
#ifndef BOTW_COMPANION
            Ui::Chip(source, Ui::Right() - 16.0f, Ui::Top() - 16.0f, true, hasDot ? &dotColor : nullptr);
#endif
#ifdef BOTW_COMPANION
            if (MaterialLayer::Active())
            {
                // The card of a chest or a shrine says enough by itself
                if (!LeftPanelOpen())
                    MaterialLayer::RenderPanel(Ui::Left());
            }
            else
#endif
            if (!LeftPanelOpen())
            {
                Ui::Chip(Localization::Get(Localization::Text::MapCompletion) + " " +
                         MapCompletion::Format(MapCompletion::Hundredths(MapEntriesFound()), '.'),
                         Ui::Left() + 16.0f, Ui::Top() - 16.0f, false);
            }
        }

        Ui::DrawToast();

        std::vector<Ui::Hint> hints;
        std::string context;
        BuildHints(hints, context);
        Ui::Footer(hints, context);
    }
}

bool Map::Init()
{
    Log("MAP: initialization begin");
    Data::LoadPaths();

    m_ProjectionMatrix = glm::ortho(-m_CameraWidth / 2, m_CameraWidth / 2, -m_CameraHeight / 2, m_CameraHeight / 2, -1.0f, 1.0f);

    // Map image
    m_MapBackground.Create("romfs:/map-lowres.png");
    m_MapBackground.m_ProjectionMatrix = &m_ProjectionMatrix;
    m_MapBackground.m_ViewMatrix = &m_ViewMatrix;
    MapHd::Init();

    // Load font: the console's own
    if (m_Font.LoadSystem() != 1)
    {
        Log("MAP: font initialization failed");
        return false;
    }
    m_Font.m_ViewMatrix = &m_ViewMatrix;

    m_LineRenderer = new LineRenderer();
    s_HeroPathLines = new LineRenderer(4096);
    Ui::Init();
    // The font only draws the interface: on its virtual screen (Ui::Zoom).
    m_Font.m_ProjectionMatrix = Ui::Projection();

    m_KorokDialog = new KorokDialog();
    m_ObjectInfo = new ObjectInfo();
    m_ImageViewer = new ImageViewer();

    // Create UI
    m_Legend = new Legend();
    m_NoSavefileDialog = new Dialog();
    m_GameRunningDialog = new Dialog();

    // Below the chip that tells where the progress comes from

    s_PlayerMarker.Create("romfs:/player.png");
    s_PlayerMarker.m_Scale = 0.5f;
    s_PlayerMarker.m_ProjectionMatrix = &m_ProjectionMatrix;
    s_PlayerMarker.m_ViewMatrix = nullptr;

    s_Crosshair.Create("romfs:/crosshair.png");
    s_Crosshair.m_Scale = 0.5f;
    s_Crosshair.m_ProjectionMatrix = &m_ProjectionMatrix;
    s_Crosshair.m_ViewMatrix = nullptr;

    // Create koroks
    m_Koroks = new MapObject<Data::Korok>[Data::KoroksCount];
    MapObject<Data::Korok>::Init("romfs:/korokseed.png", Data::KoroksCount);

    // Create shrines
    m_Shrines = new MapObject<Data::Shrine>[Data::ShrineCount];
    MapObject<Data::Shrine>::Init("romfs:/shrine.png", Data::ShrineCount);
    m_DLCShrines = new MapObject<Data::DLCShrine>[Data::DLCShrineCount];
    MapObject<Data::DLCShrine>::Init("romfs:/dlcshrine.png", Data::DLCShrineCount);

    // Create hinoxes
    m_Hinoxes = new MapObject<Data::Hinox>[Data::HinoxesCount];
    MapObject<Data::Hinox>::Init("romfs:/hinox.png", Data::HinoxesCount);

    // Create taluses
    m_Taluses = new MapObject<Data::Talus>[Data::TalusesCount];
    MapObject<Data::Talus>::Init("romfs:/talus.png", Data::TalusesCount);

    // Create moldugas
    m_Moldugas = new MapObject<Data::Molduga>[Data::MoldugasCount];
    MapObject<Data::Molduga>::Init("romfs:/molduga.png", Data::MoldugasCount);

    // Create the special chests, one icon per group. Their images are four times the size they are drawn at.
    m_ArmorChests = new MapObject<Data::ArmorChestIcon>[Data::ArmorChestsCount];
    MapObject<Data::ArmorChestIcon>::Init(Data::IconOf(Data::ChestGroup::Armor), Data::ArmorChestsCount);
    MapObject<Data::ArmorChestIcon>::m_SizeFactor = 0.25f;
    m_WeaponChests = new MapObject<Data::WeaponChestIcon>[Data::WeaponChestsCount];
    MapObject<Data::WeaponChestIcon>::Init(Data::IconOf(Data::ChestGroup::Weapon), Data::WeaponChestsCount);
    MapObject<Data::WeaponChestIcon>::m_SizeFactor = 0.25f;
    m_MaterialChests = new MapObject<Data::MaterialChestIcon>[Data::MaterialChestsCount];
    MapObject<Data::MaterialChestIcon>::Init(Data::IconOf(Data::ChestGroup::Material), Data::MaterialChestsCount);
    MapObject<Data::MaterialChestIcon>::m_SizeFactor = 0.25f;

    // Create breakable walls
    m_Walls = new MapObject<Data::WallIcon>[Data::WallsCount];
    MapObject<Data::WallIcon>::Init("romfs:/wall.png", Data::WallsCount);
    MapObject<Data::WallIcon>::m_SizeFactor = 0.25f;

    // Create the enemy camps: the chests that unlock when their camp is defeated, in whichever table each one is
    m_CampChests.clear();
    const auto addCamps = [](const Data::Chest* chests, int count)
    {
        for (int i = 0; i < count; ++i)
            if (chests[i].flags & Data::ChestEnemyCamp)
                m_CampChests.push_back(&chests[i]);
    };
    addCamps(Data::Chests, Data::ChestsCount);
    addCamps(Data::ArmorChests, Data::ArmorChestsCount);
    addCamps(Data::WeaponChests, Data::WeaponChestsCount);
    addCamps(Data::MaterialChests, Data::MaterialChestsCount);
    m_Camps = new MapObject<Data::CampIcon>[m_CampChests.size()];
    MapObject<Data::CampIcon>::Init("romfs:/camp.png", static_cast<int>(m_CampChests.size()));
    MapObject<Data::CampIcon>::m_SizeFactor = 0.25f;

    // Create the Lynels
    m_Lynels = new MapObject<Data::LynelIcon>[Data::LynelsCount];
    MapObject<Data::LynelIcon>::Init("romfs:/lynel.png", Data::LynelsCount);
    MapObject<Data::LynelIcon>::m_SizeFactor = 0.25f;

    // Create the quests, from the SD card (none without the file). Their images are four times the size drawn.
    QuestMap::Load("sdmc:/switch/botw-unexplored/quests.txt");
    Log("MAP:", QuestMap::LoadNote());
#ifdef BOTW_COMPANION
    // The shrines' names and trials (0.2.5), from the SD card too
    ShrineTexts::Load("sdmc:/switch/botw-companion/shrines.txt");
    Log("MAP:", ShrineTexts::LoadNote());
#endif
    const int questSlots = std::max(1, static_cast<int>(QuestMap::Entries().size()));
    m_Quests = new MapObject<Data::QuestIcon>[questSlots];
    MapObject<Data::QuestIcon>::Init("romfs:/quest.png", questSlots);
    MapObject<Data::QuestIcon>::m_SizeFactor = 0.25f;
    m_LaterQuests = new MapObject<Data::QuestLaterIcon>[questSlots];
    MapObject<Data::QuestLaterIcon>::Init("romfs:/questlater.png", questSlots);
    MapObject<Data::QuestLaterIcon>::m_SizeFactor = 0.25f;
    m_ActiveQuests = new MapObject<Data::QuestActiveIcon>[questSlots * QuestMap::MaxMarkers];
    MapObject<Data::QuestActiveIcon>::Init("romfs:/questactive.png", questSlots * QuestMap::MaxMarkers);
    MapObject<Data::QuestActiveIcon>::m_SizeFactor = 0.25f;

    // Create the locations (from zayr13 to zayr24 only counted, not drawn). Their image is four times the size drawn.
    m_Locations = new MapObject<Data::LocationIcon>[Data::LocationsCount];
    MapObject<Data::LocationIcon>::Init("romfs:/location.png", Data::LocationsCount);
    MapObject<Data::LocationIcon>::m_SizeFactor = 0.25f;

    // Create the towers and the Great Fairy fountains (zayr10 drew them through the location names; from zayr13 to
    // zayr27 they were only counted in Progress), where their locations are
    m_Towers = new MapObject<Data::TowerIcon>[TowerCount];
    MapObject<Data::TowerIcon>::Init("romfs:/tower.png", TowerCount);
    MapObject<Data::TowerIcon>::m_SizeFactor = 0.25f;
    m_Fairies = new MapObject<Data::FairyIcon>[FairyCount];
    MapObject<Data::FairyIcon>::Init("romfs:/fairy.png", FairyCount);
    MapObject<Data::FairyIcon>::m_SizeFactor = 0.25f;
    {
        int towers = 0, fairies = 0;
        for (int i = 0; i < LocationState::Count; ++i)
        {
            const LocationState::Entry& entry = LocationState::Table()[i];
            const Data::Location* location = nullptr;
            for (int j = 0; j < Data::LocationsCount && !location; ++j)
                if (Data::Locations[j].hash == entry.locationHash)
                    location = &Data::Locations[j];
            if (entry.kind == LocationState::Kind::Tower && towers < TowerCount)
                m_TowerLocations[towers++] = location;
            else if (entry.kind == LocationState::Kind::GreatFairy && fairies < FairyCount)
                m_FairyLocations[fairies++] = location;
        }
    }

    UpdateMapObjects();
    Log("MAP: initialization complete");
    return true;
}

void Map::UpdateMapObjects(bool recenter)
{
    if (!SavefileIO::LoadedSavefile)
        return;

    bool manualProgressChanged = false;

    for (int i = 0; i < Data::KoroksCount; i++) // Korok
    {
        m_Koroks[i].m_Position = glm::vec2(Data::Koroks[i].x, -Data::Koroks[i].y) * MapScale;

        m_Koroks[i].m_ObjectData = &Data::Koroks[i];

        // Check if the korok has been found (if the found vector contains it)
        const bool foundInSave = std::find(
            SavefileIO::foundKoroks.begin(),
            SavefileIO::foundKoroks.end(),
            &Data::Koroks[i]) != SavefileIO::foundKoroks.end();
        m_Koroks[i].m_Found = ResolveFound(Data::ObjectType::Korok, Data::Koroks[i].hash, foundInSave, manualProgressChanged);
    }

    for (int i = 0; i < Data::ShrineCount; i++) // Shrine
    {
        m_Shrines[i].m_Position = glm::vec2(Data::Shrines[i].x, -Data::Shrines[i].y) * MapScale;

        // Check if the korok has been found (if the found vector contains it)
        const bool foundInSave = std::find(
            SavefileIO::foundShrines.begin(),
            SavefileIO::foundShrines.end(),
            &Data::Shrines[i]) != SavefileIO::foundShrines.end();
        m_Shrines[i].m_Found = ResolveFound(Data::ObjectType::Shrine, Data::Shrines[i].hash, foundInSave, manualProgressChanged);
        m_Shrines[i].m_Pending = foundInSave && !(SavefileIO::IsShrineCleared(Data::Shrines[i].hash) &&
                                                  SavefileIO::HasAllShrineChests(Data::Shrines[i].hash));
    }

    for (int i = 0; i < Data::DLCShrineCount; i++) // DLC Shrine
    {
        m_DLCShrines[i].m_Position = glm::vec2(Data::DLCShrines[i].x, -Data::DLCShrines[i].y) * MapScale;

        // Check if the korok has been found (if the found vector contains it)
        const bool foundInSave = std::find(
            SavefileIO::foundDLCShrines.begin(),
            SavefileIO::foundDLCShrines.end(),
            &Data::DLCShrines[i]) != SavefileIO::foundDLCShrines.end();
        m_DLCShrines[i].m_Found = ResolveFound(Data::ObjectType::DLCShrine, Data::DLCShrines[i].hash, foundInSave, manualProgressChanged);
        m_DLCShrines[i].m_Pending = foundInSave && !(SavefileIO::IsShrineCleared(Data::DLCShrines[i].hash) &&
                                                     SavefileIO::HasAllShrineChests(Data::DLCShrines[i].hash));
    }

    for (int i = 0; i < Data::HinoxesCount; i++) // Hinox
    {
        m_Hinoxes[i].m_Position = glm::vec2(Data::Hinoxes[i].x, -Data::Hinoxes[i].y) * MapScale;

        // Check if the korok has been found (if the found vector contains it)
        const bool foundInSave = std::find(
            SavefileIO::defeatedHinoxes.begin(),
            SavefileIO::defeatedHinoxes.end(),
            &Data::Hinoxes[i]) != SavefileIO::defeatedHinoxes.end();
        m_Hinoxes[i].m_Found = ResolveFound(Data::ObjectType::Hinox, Data::Hinoxes[i].hash, foundInSave, manualProgressChanged);
    }

    for (int i = 0; i < Data::TalusesCount; i++) // Talus
    {
        m_Taluses[i].m_Position = glm::vec2(Data::Taluses[i].x, -Data::Taluses[i].y) * MapScale;

        // Check if the korok has been found (if the found vector contains it)
        const bool foundInSave = std::find(
            SavefileIO::defeatedTaluses.begin(),
            SavefileIO::defeatedTaluses.end(),
            &Data::Taluses[i]) != SavefileIO::defeatedTaluses.end();
        m_Taluses[i].m_Found = ResolveFound(Data::ObjectType::Talus, Data::Taluses[i].hash, foundInSave, manualProgressChanged);
    }

    for (int i = 0; i < Data::MoldugasCount; i++) // Molduga
    {
        m_Moldugas[i].m_Position = glm::vec2(Data::Moldugas[i].x, -Data::Moldugas[i].y) * MapScale;

        // Check if the korok has been found (if the found vector contains it)
        const bool foundInSave = std::find(
            SavefileIO::defeatedMoldugas.begin(),
            SavefileIO::defeatedMoldugas.end(),
            &Data::Moldugas[i]) != SavefileIO::defeatedMoldugas.end();
        m_Moldugas[i].m_Found = ResolveFound(Data::ObjectType::Molduga, Data::Moldugas[i].hash, foundInSave, manualProgressChanged);
    }

    for (int i = 0; i < Data::LocationsCount; i++) // Locations: the third part of the map completion
    {
        m_Locations[i].m_Position = glm::vec2(Data::Locations[i].x, -Data::Locations[i].y) * MapScale;
        const bool foundInSave = std::find(
            SavefileIO::visitedLocations.begin(),
            SavefileIO::visitedLocations.end(),
            &Data::Locations[i]) != SavefileIO::visitedLocations.end();
        m_Locations[i].m_Found = ResolveFound(Data::ObjectType::Location, Data::Locations[i].hash, foundInSave, manualProgressChanged);
    }

    // Chests: those of Master Mode only exist there; those of the Expansion Pass need it (an opened one,
    // the Champions' Ballad or a Master Mode save show that the game has it).
    const bool dlcChests = SavefileIO::HasExpansionPass();
    int chestsItemHad = 0;
    const auto placeChest = [&](auto& object, const Data::Chest& chest)
    {
        const Data::ObjectType type = Data::ObjectType::SpecialChest;
        object.m_Position = glm::vec2(chest.x, -chest.y) * MapScale;
        object.m_Excluded = ((chest.flags & Data::ChestMasterModeOnly) && !m_LoadMasterMode) ||
                            ((chest.flags & Data::ChestDlc) && !dlcChests);
        // An armor-group chest whose item the player already has (bought, given, found elsewhere) has nothing left
        // to give: it counts as done, like an opened one (zayr29)
        const bool opened = SavefileIO::IsChestOpened(chest.hash);
        const bool had = !opened && Data::GroupOf(chest.contents) == Data::ChestGroup::Armor &&
                         SavefileIO::HasChestItem(chest.item);
        chestsItemHad += !object.m_Excluded && had;
        object.m_Found = !object.m_Excluded && ResolveFound(type, chest.hash, opened || had, manualProgressChanged);
    };
    for (int i = 0; i < Data::ArmorChestsCount; i++)
        placeChest(m_ArmorChests[i], Data::ArmorChests[i]);
    for (int i = 0; i < Data::WeaponChestsCount; i++)
        placeChest(m_WeaponChests[i], Data::WeaponChests[i]);
    for (int i = 0; i < Data::MaterialChestsCount; i++)
        placeChest(m_MaterialChests[i], Data::MaterialChests[i]);
    Log("MAP: armor-group chests not opened whose item the player already has:", chestsItemHad);

    // The enemy camps: done once their chest is opened, even when its item is had
    for (size_t i = 0; i < m_CampChests.size(); i++)
    {
        const Data::Chest& chest = *m_CampChests[i];
        m_Camps[i].m_Position = glm::vec2(chest.x, -chest.y) * MapScale;
        m_Camps[i].m_Excluded = ((chest.flags & Data::ChestMasterModeOnly) && !m_LoadMasterMode) ||
                                ((chest.flags & Data::ChestDlc) && !dlcChests);
        m_Camps[i].m_Found = !m_Camps[i].m_Excluded &&
                             ResolveFound(Data::ObjectType::EnemyCamp, chest.hash, SavefileIO::IsChestOpened(chest.hash),
                                          manualProgressChanged);
    }

    // The Lynels: of those that are not always there, only the ones there now. Found while defeated, until the
    // Blood Moon brings them back, so they are not marked by hand.
    for (int i = 0; i < Data::LynelsCount; i++)
    {
        const Data::Lynel& lynel = Data::Lynels[i];
        m_Lynels[i].m_Position = glm::vec2(lynel.x, -lynel.y) * MapScale;
        m_Lynels[i].m_Excluded = (lynel.masterMode && !m_LoadMasterMode) ||
                                 (lynel.from != 0 && !SavefileIO::IsProgressFlagSet(lynel.from)) ||
                                 (lynel.until != 0 && SavefileIO::IsProgressFlagSet(lynel.until));
        m_Lynels[i].m_Found = !m_Lynels[i].m_Excluded && SavefileIO::IsLynelDefeated(lynel.hash);
    }

    for (int i = 0; i < Data::WallsCount; i++) // Breakable walls
    {
        m_Walls[i].m_Position = glm::vec2(Data::Walls[i].x, -Data::Walls[i].y) * MapScale;
        m_Walls[i].m_Found = ResolveFound(Data::ObjectType::BreakableWall, Data::Walls[i].hash,
                                          SavefileIO::IsWallBroken(Data::Walls[i].hash), manualProgressChanged);
    }

    // Towers and Great Fairy fountains: where their locations are, found once activated or awakened
    const auto placeState = [&](auto& object, const Data::Location* location, Data::ObjectType type)
    {
        object.m_Excluded = location == nullptr;
        if (!location)
            return;
        object.m_Position = glm::vec2(location->x, -location->y) * MapScale;
        object.m_Found = ResolveFound(type, location->hash, SavefileIO::IsLocationStateDone(location->hash),
                                      manualProgressChanged);
    };
    for (int i = 0; i < TowerCount; i++)
        placeState(m_Towers[i], m_TowerLocations[i], Data::ObjectType::Tower);
    for (int i = 0; i < FairyCount; i++)
        placeState(m_Fairies[i], m_FairyLocations[i], Data::ObjectType::GreatFairy);

    // The quests not taken yet: those that can be taken now in one list, those that wait for something in the
    // other; the Expansion Pass ones only with it. Taken or done counts as found. The main quests only show while in
    // progress, where their step leads, like the other quests in progress.
    const std::vector<QuestMap::Entry>& quests = QuestMap::Entries();
    const auto isSet = [](uint32_t hash) { return SavefileIO::IsProgressFlagSet(hash); };
    int questCounts[4] = {0, 0, 0, 0}; // now, later, taken, not in this game
    int activeCount = 0, activeMarked = 0;
    for (size_t i = 0; i < quests.size(); ++i)
    {
        const QuestMap::Entry& quest = quests[i];
        const bool taken = SavefileIO::IsProgressFlagSet(quest.startHash) || SavefileIO::IsProgressFlagSet(quest.finishHash);
        const bool exists = !quest.dlc || SavefileIO::HasExpansionPass();
        const bool available = QuestMap::CanBeTaken(quest, isSet, SavefileIO::HasExpansionPass());
        const glm::vec2 position = glm::vec2(quest.x, -quest.z) * MapScale;
        m_Quests[i].m_Position = position;
        m_Quests[i].m_Found = taken;
        m_Quests[i].m_Excluded = !exists || !available || quest.main;
        m_LaterQuests[i].m_Position = position;
        m_LaterQuests[i].m_Found = taken;
        m_LaterQuests[i].m_Excluded = !exists || available || quest.main;
        if (!quest.main)
            questCounts[!exists ? 3 : (taken ? 2 : (available ? 0 : 1))]++;

        // In progress: a marker for each of the game's markers of the current step still on, or one where the quest
        // was taken when the step has none
        const int step = exists ? QuestMap::CurrentStep(quest, isSet) : -1;
        std::vector<QuestMap::Marker> markers = QuestMap::ActiveMarkers(quest, step, isSet);
        if (step >= 0)
        {
            ++activeCount;
            activeMarked += !markers.empty();
            if (markers.empty())
                markers.push_back({quest.x, quest.z, 0});
        }
        for (int k = 0; k < QuestMap::MaxMarkers; ++k)
        {
            MapObject<Data::QuestActiveIcon>& active = m_ActiveQuests[i * QuestMap::MaxMarkers + k];
            const bool used = k < static_cast<int>(markers.size());
            active.m_Excluded = !used;
            active.m_Found = false;
            if (used)
                active.m_Position = glm::vec2(markers[k].x, -markers[k].z) * MapScale;
        }
    }
    if (!quests.empty())
    {
        Log("MAP: quests to take now:", questCounts[0]);
        Log("MAP: quests waiting for something first:", questCounts[1]);
        Log("MAP: quests taken or done:", questCounts[2]);
        Log("MAP: quests in progress (main ones too):", activeCount);
        Log("MAP: quests in progress with the game's marker on their step:", activeMarked);
    }

    if (manualProgressChanged)
        ManualProgress::Flush();

    // Start where Link is (the last save, or right now when read from the running game).
    s_NextMissingActive = false;
    if (recenter && HasPlayerPosition())
    {
        m_CameraPosition = PlayerMapPosition();
        m_CursorPosition = m_CameraPosition;
        m_HasTargetCameraPosition = false;
    }

    Log("Updated map objects");
}

void Map::Update()
{
    if (m_Pad == nullptr) return;

#ifndef BOTW_COMPANION
    Ui::Tick(); // the BotW Companion ticks in its main loop, on every section (0.2.8: the toasts of a tab waited here)
#endif

    u64 buttonsPressed = padGetButtonsDown(m_Pad);

    const bool imageViewerWasOpen = m_ImageViewer != nullptr && m_ImageViewer->IsOpen();
    if (imageViewerWasOpen)
    {
        if (buttonsPressed & HidNpadButton_B) // zayr7: B goes back everywhere
            m_ImageViewer->Close();
        buttonsPressed = 0;
    }

    float zoomAmount = 0.015f;
    float dragAmont = 0.85f;
    float analogStickMovementSpeed = 10.0f;

    // Handle zooming like BotW
    HidAnalogStickState analog_stick_r = padGetStickPos(m_Pad, 1);

    // Get the stick position between -1.0f and 1.0f, instead of -32767 and 32767
    glm::vec2 stickRPosition = glm::vec2((float)analog_stick_r.x / (float)JOYSTICK_MAX, (float)analog_stick_r.y / (float)JOYSTICK_MAX);

    // A dialog (no save, the game open without a copy) takes the buttons: nothing moves behind it (0.2.8: the
    // sticks, the zoom, X, a touch and the legend did).
    const bool modalDialogOpen = ModalDialogOpen();

    float deadzone = 0.1f;
    if (!imageViewerWasOpen && !modalDialogOpen && fabs(stickRPosition.y) >= deadzone)
        m_Zoom *= 1.0f + zoomAmount * stickRPosition.y;

    // Reset zoom if pressing L or R stick
    if (!imageViewerWasOpen && !modalDialogOpen && (buttonsPressed & HidNpadButton_StickL))
    {
        m_Zoom = m_DefaultZoom;
        m_CameraPosition = HasPlayerPosition() ? PlayerMapPosition() : glm::vec2(0.0f, 0.0f);
        m_HasTargetCameraPosition = false;
    }

    // L glides to Link and keeps the zoom (in the BotW Companion L and R change the section: Y does it, below)
#ifndef BOTW_COMPANION
    if (!imageViewerWasOpen && (buttonsPressed & HidNpadButton_L) && HasPlayerPosition())
    {
        m_TargetCameraPosition = PlayerMapPosition();
        m_HasTargetCameraPosition = true;
        m_CursorFollowsTarget = true;
    }
#endif

#ifdef BOTW_COMPANION
    // 0.2.15: over a material's places, A goes to the next nearest, ZL/ZR change the source and B or the legend bring
    // the whole map back. The sticks, the D-Pad and Y work as ever; there is nothing to open. On a trip from a tab
    // (0.2.17) B goes back to it, and X brings the whole map.
    const bool materialShown = MaterialLayer::Active() && !MaterialLayer::OverMap();
    if (materialShown && !imageViewerWasOpen && !modalDialogOpen)
    {
        if ((buttonsPressed & HidNpadButton_A) && MaterialLayer::HasStops())
        {
            MaterialLayer::StepStop(1);
            GoToMaterial(false);
        }
        else if ((buttonsPressed & (HidNpadButton_ZL | HidNpadButton_ZR)) && MaterialLayer::SourceCount() > 1)
        {
            MaterialLayer::StepSource((buttonsPressed & HidNpadButton_ZR) ? 1 : -1);
            GoToMaterial(true);
        }
        else if ((buttonsPressed & HidNpadButton_Y) && HasPlayerPosition()) // here: with a card open Y is the card's
        {
            m_TargetCameraPosition = PlayerMapPosition();
            m_HasTargetCameraPosition = true;
            m_CursorFollowsTarget = true;
        }
        else if ((buttonsPressed & HidNpadButton_B) && s_Trip.on)
            EndTrip();
        else if (buttonsPressed & (HidNpadButton_B | HidNpadButton_X))
        {
            MaterialLayer::Close();
            CloseInfoPanels();
            if (s_Trip.on)
                buttonsPressed &= ~static_cast<u64>(HidNpadButton_X);
            s_Trip.on = false;
        }
        buttonsPressed &= ~static_cast<u64>(HidNpadButton_A | HidNpadButton_ZL | HidNpadButton_ZR | HidNpadButton_B |
                                            HidNpadButton_Y);
    }
    // The pins of a piece of armor (0.2.17): the map works as ever under them, but ZL/ZR go through its places and B,
    // with nothing opened by hand, goes back to the tab.
    else if (MaterialLayer::OverMap() && !imageViewerWasOpen && !modalDialogOpen)
    {
        if ((buttonsPressed & (HidNpadButton_ZL | HidNpadButton_ZR)) && MaterialLayer::SourceCount() > 1 && !m_Legend->m_IsOpen)
        {
            MaterialLayer::StepSource((buttonsPressed & HidNpadButton_ZR) ? 1 : -1);
            GoToMaterial(true);
        }
        if ((buttonsPressed & HidNpadButton_B) && s_Trip.on &&
            (!LeftPanelOpen() || (s_HasPlaceCard && IsOpenCard(s_PlaceCard))))
        {
            EndTrip();
            buttonsPressed &= ~static_cast<u64>(HidNpadButton_B);
        }
        if (!m_Legend->m_IsOpen)
            buttonsPressed &= ~static_cast<u64>(HidNpadButton_ZL | HidNpadButton_ZR);
    }
#endif

    // zayr7: X only opens and closes the legend; an open card or Korok hint gives way to it
    if (!imageViewerWasOpen && (buttonsPressed & HidNpadButton_X) && !modalDialogOpen)
    {
        if (m_Legend->m_IsOpen)
            m_Legend->m_IsOpen = false;
        else
        {
            CloseInfoPanels();
            m_Legend->m_IsOpen = true;
        }
    }

    // zayr7: Y marks the open Korok hint or card as found; with neither open it toggles master mode
    if (!imageViewerWasOpen && (buttonsPressed & HidNpadButton_Y) && m_KorokDialog->m_IsOpen)
    {
        if (CanMarkByHand() && m_KorokDialog->m_KorokIndex >= 0 && !m_Koroks[m_KorokDialog->m_KorokIndex].m_Found)
        {
            m_Koroks[m_KorokDialog->m_KorokIndex].m_Found = true;
            if (ManualProgress::MarkFound(CurrentProgressContext(), Data::ObjectType::Korok,
                                          m_Koroks[m_KorokDialog->m_KorokIndex].m_ObjectData->hash))
                ManualProgress::Flush();
            Ui::Toast(Localization::Get(Localization::Text::ToastMarked));
        }
    }
    else if (!imageViewerWasOpen && (buttonsPressed & HidNpadButton_Y) && m_ObjectInfo->m_IsOpen)
        MarkSelectedObjectFound();
    else if (!imageViewerWasOpen && !modalDialogOpen && (buttonsPressed & HidNpadButton_Y))
    {
#ifdef BOTW_COMPANION
        // The companion: Y glides to Link (L changes the section). The Master Mode waits for a place in the legend.
        if (HasPlayerPosition())
        {
            m_TargetCameraPosition = PlayerMapPosition();
            m_HasTargetCameraPosition = true;
            m_CursorFollowsTarget = true;
        }
#else
        if (SavefileIO::MostRecentMasterModeFile != -1 && SavefileIO::MostRecentNormalModeFile != -1)
        {
            const bool requestedMode = !m_LoadMasterMode;
            if (SavefileIO::LoadGamesave(requestedMode))
            {
                m_LoadMasterMode = ModeChangeDecision::Resolve(m_LoadMasterMode, requestedMode, true);
                UpdateMapObjects();
            }
        }
#endif
    }

    // "-" reads the progress again (the running game's, when the app was opened from the Album)
    if (!imageViewerWasOpen && !modalDialogOpen && (buttonsPressed & HidNpadButton_Minus))
        Sync();

    // zayr7: B closes the panel on top (the image viewer is handled above)
    if (!imageViewerWasOpen && (buttonsPressed & HidNpadButton_B))
    {
        if (m_KorokDialog->m_IsOpen)
            m_KorokDialog->SetOpen(false);
        else if (m_ObjectInfo->m_IsOpen)
            m_ObjectInfo->SetOpen(false);
        else if (m_Legend->m_IsOpen)
            m_Legend->m_IsOpen = false;
    }

    // A on a Korok card shows its photo full screen
    if (!imageViewerWasOpen && (buttonsPressed & HidNpadButton_A) && m_KorokDialog->m_IsOpen && m_KorokDialog->HasImage())
        m_ImageViewer->Open(m_KorokDialog->m_Image);

    // Analog stick camera movement
    // Read the sticks' position
    HidAnalogStickState analog_stick_l = padGetStickPos(m_Pad, 0);

    // Get the stick position between -1.0f and 1.0f, instead of -32767 and 32767
    glm::vec2 stickLPosition = glm::vec2((float)analog_stick_l.x / (float)JOYSTICK_MAX, (float)analog_stick_l.y / (float)JOYSTICK_MAX);

    float distanceToCenter = glm::distance(stickLPosition, glm::vec2(0.0f, 0.0f));
    if (!imageViewerWasOpen && !modalDialogOpen && distanceToCenter >= deadzone)
    {
        m_CameraPosition += stickLPosition * (analogStickMovementSpeed / m_Zoom);
        m_HasTargetCameraPosition = false;
        m_CursorFollowsTarget = false;
    }

    bool cardInTheWay = m_KorokDialog->m_IsOpen || m_ObjectInfo->m_IsOpen;
#ifdef BOTW_COMPANION
    cardInTheWay = cardInTheWay && !materialShown; // the card of a mini-boss opens by itself
#endif
    if (!imageViewerWasOpen && !m_Legend->m_IsOpen && !cardInTheWay && !modalDialogOpen)
    {
        // zayr7: the cursor is the crosshair at the screen center; the D-Pad moves the map under it:
        // a step for each press, then it keeps going while held.
        const u64 dpad = HidNpadButton_Left | HidNpadButton_Right | HidNpadButton_Up | HidNpadButton_Down;
        const u64 held = padGetButtons(m_Pad);
        s_DpadHeldFrames = (held & dpad) ? s_DpadHeldFrames + 1 : 0;
        const u64 moving = (buttonsPressed & dpad) ? (buttonsPressed & dpad) : (s_DpadHeldFrames > 18 ? (held & dpad) : 0);
        const float cursorStep = ((buttonsPressed & dpad) ? 12.0f : 5.0f) / m_Zoom;
        glm::vec2 step(0.0f, 0.0f);
        if (moving & HidNpadButton_Left) step.x -= cursorStep;
        if (moving & HidNpadButton_Right) step.x += cursorStep;
        if (moving & HidNpadButton_Up) step.y += cursorStep;
        if (moving & HidNpadButton_Down) step.y -= cursorStep;
        if (step.x != 0.0f || step.y != 0.0f)
        {
            m_CameraPosition += step;
            m_HasTargetCameraPosition = false;
            m_CursorFollowsTarget = false;
        }
        if ((buttonsPressed & HidNpadButton_A) && SavefileIO::LoadedSavefile && !OpenNearestObject(m_CameraPosition))
        {
#ifdef BOTW_COMPANION
            FocusNearestToCenter(); // nothing under the aim: the missing one nearest to it (R before the companion)
#else
            Ui::Toast(Localization::Get(Localization::Text::ToastNothingHere), true);
#endif
        }
    }
    else
        s_DpadHeldFrames = 0;
#ifdef BOTW_COMPANION
    // Left/Right on a card: the next or previous of the icons drawn over each other where A opened it
    if (!imageViewerWasOpen && !modalDialogOpen && (m_ObjectInfo->m_IsOpen || m_KorokDialog->m_IsOpen))
    {
        if (buttonsPressed & HidNpadButton_Right)
            StepStack(1);
        else if (buttonsPressed & HidNpadButton_Left)
            StepStack(-1);
    }
    // ZR shows or hides the Hero's Path, on the map and with the legend open (chosen by the user on 03/12 over reaching
    // its key in the legend, where up and down had to go around the columns to it)
    else if (!imageViewerWasOpen && !modalDialogOpen && SavefileIO::LoadedSavefile && (buttonsPressed & HidNpadButton_ZR))
    {
        // Nothing to draw (a save without its tracker files, or the game open with no copy of the path): until 0.2.8 it
        // said "on" all the same.
        if (SavefileIO::GetHeroPath().segments.empty())
            Ui::Toast(Localization::Get(Localization::Text::HeroPathNone));
        else
        {
            const bool on = m_Legend->m_Buttons[IconButton::HeroPath]->Click(m_Legend);
            Ui::Toast(Localization::Get(on ? Localization::Text::HeroPathOn : Localization::Text::HeroPathOff));
        }
    }
#else
    // ZR/ZL/R open the card of the object they pick, so they also work with a card or the legend open.
    if (!imageViewerWasOpen && !modalDialogOpen && (buttonsPressed & HidNpadButton_ZR))
        FocusMissing(1);
    else if (!imageViewerWasOpen && !modalDialogOpen && (buttonsPressed & HidNpadButton_ZL))
        FocusMissing(-1);
    else if (!imageViewerWasOpen && !modalDialogOpen && (buttonsPressed & HidNpadButton_R))
        FocusNearestToCenter();
#endif

    if (!imageViewerWasOpen && m_HasTargetCameraPosition)
    {
        const glm::vec2 delta = m_TargetCameraPosition - m_CameraPosition;
        if (glm::dot(delta, delta) < 1.0f)
        {
            m_CameraPosition = m_TargetCameraPosition;
            m_HasTargetCameraPosition = false;
            if (m_CursorFollowsTarget)
            {
                m_CursorPosition = m_TargetCameraPosition;
                m_CursorFollowsTarget = false;
            }
        }
        else
            m_CameraPosition += delta * 0.12f;
    }
    ClampCamera();
    ClampCursorToViewport();

    // With the legend or a card open the map slides to the right, so that what is under the aim
    // stays in the middle of the part of the screen that is free.
    const float shiftTarget = LeftPanelOpen() && !ModalDialogOpen() ? Ui::PanelWidth * Ui::Zoom * 0.5f : 0.0f;
    m_ViewShift += (shiftTarget - m_ViewShift) * 0.25f;
    if (std::fabs(shiftTarget - m_ViewShift) < 0.5f)
        m_ViewShift = shiftTarget;

    UpdateViewMatrix();

    // Touch routing keeps card controls local while allowing selection and dragging on the free map area.
    HidTouchScreenState state={0};
    if (hidGetTouchScreenStates(&state, 1)) {
        const bool hasTouch = state.count >= 1;
        const glm::vec2 touchPosition = hasTouch
            ? glm::vec2(state.touches[0].x - m_CameraWidth / 2, -(state.touches[0].y - m_CameraHeight / 2))
            : glm::vec2(0.0f);
        const glm::vec2 uiTouch = Ui::FromScreen(touchPosition); // the interface has its own, zoomed, screen

        if (imageViewerWasOpen)
        {
            m_IsDragging = false;
            if (state.count != m_PrevTouchCount)
            {
                if (state.count == 1)
                    m_ImageViewer->Close();
                m_PrevTouchCount = state.count;
            }
        }
        else
        {
            if (state.count != m_PrevTouchCount)
            {
                m_PrevTouchCount = state.count;
                const bool onDialog = (m_Legend->m_IsOpen && m_Legend->IsPositionOnLegend(uiTouch)) ||
                    m_NoSavefileDialog->m_IsOpen ||
                    m_GameRunningDialog->m_IsOpen;
                const bool onKorokCard = m_KorokDialog->m_IsOpen && m_KorokDialog->IsPositionOn(uiTouch);
                const bool onObjectCard = m_ObjectInfo->m_IsOpen && m_ObjectInfo->IsPositionOn(uiTouch);
                const bool onFooter = uiTouch.y < Ui::Bottom() + Ui::FooterHeight;

                if (state.count == 1 && !onDialog && !onFooter && !modalDialogOpen)
                {
                    m_HasTargetCameraPosition = false;
                    m_CursorFollowsTarget = false;
                    if (onKorokCard || onObjectCard)
                    {
                        m_IsDragging = false;
                        if (onKorokCard && m_KorokDialog->IsImagePositionOn(uiTouch))
                            m_ImageViewer->Open(m_KorokDialog->m_Image);
                    }
                    else
                    {
                        bool selected = false;
#ifdef BOTW_COMPANION
                        if (!MaterialLayer::Active() || MaterialLayer::OverMap())
#endif
                            selected = SavefileIO::LoadedSavefile && OpenNearestObject(ScreenToMap(touchPosition));
                        m_IsDragging = !selected;
                        m_PrevTouchPosition = touchPosition;
                    }
                }
                else if (state.count == 0)
                    m_IsDragging = false;
            }

            if (hasTouch && m_IsDragging)
            {
                const glm::vec2 delta = m_PrevTouchPosition - touchPosition;
                m_CameraPosition += (delta * dragAmont) / m_Zoom;
                m_PrevTouchPosition = touchPosition;
            }
        }
    }

    ClampCamera();
    UpdateViewMatrix();

    if (m_Legend->m_IsOpen && !modalDialogOpen)
        m_Legend->Update();

    if (m_NoSavefileDialog->m_IsOpen)
        m_NoSavefileDialog->Update();
    if (m_GameRunningDialog->m_IsOpen)
        m_GameRunningDialog->Update();

    // Update objects
    if (SavefileIO::LoadedSavefile)
    {
        // Clear the meshes during the first iteration of the loop (i == 0) == true
        for (int i = 0; i < Data::KoroksCount; i++)
            m_Koroks[i].Update(i == 0);
        for (int i = 0; i < Data::ShrineCount; i++)
            m_Shrines[i].Update(i == 0);
        for (int i = 0; i < Data::DLCShrineCount; i++)
            m_DLCShrines[i].Update(i == 0);
        for (int i = 0; i < Data::HinoxesCount; i++)
            m_Hinoxes[i].Update(i == 0);
        for (int i = 0; i < Data::TalusesCount; i++)
            m_Taluses[i].Update(i == 0);
        for (int i = 0; i < Data::MoldugasCount; i++)
            m_Moldugas[i].Update(i == 0);
        if (m_Legend->m_Show[IconButton::ButtonTypes::Locations])
            for (int i = 0; i < Data::LocationsCount; i++)
                m_Locations[i].Update(i == 0);
        if (m_Legend->m_Show[IconButton::ButtonTypes::Towers])
            for (int i = 0; i < TowerCount; i++)
                m_Towers[i].Update(i == 0);
        if (m_Legend->m_Show[IconButton::ButtonTypes::GreatFairies])
            for (int i = 0; i < FairyCount; i++)
                m_Fairies[i].Update(i == 0);
        // The chests start switched off: their meshes are only built while they show.
        if (m_Legend->m_Show[IconButton::ButtonTypes::RareChests])
        {
            for (int i = 0; i < Data::ArmorChestsCount; i++)
                m_ArmorChests[i].Update(i == 0);
            for (int i = 0; i < Data::WeaponChestsCount; i++)
                m_WeaponChests[i].Update(i == 0);
            for (int i = 0; i < Data::MaterialChestsCount; i++)
                m_MaterialChests[i].Update(i == 0);
        }
        if (m_Legend->m_Show[IconButton::ButtonTypes::Walls])
            for (int i = 0; i < Data::WallsCount; i++)
                m_Walls[i].Update(i == 0);
        if (m_Legend->m_Show[IconButton::ButtonTypes::EnemyCamps])
            for (size_t i = 0; i < m_CampChests.size(); i++)
                m_Camps[i].Update(i == 0);
        if (m_Legend->m_Show[IconButton::ButtonTypes::Lynels])
            for (int i = 0; i < Data::LynelsCount; i++)
                m_Lynels[i].Update(i == 0);
        if (m_Legend->m_Show[IconButton::ButtonTypes::Quests])
            for (size_t i = 0; i < QuestMap::Entries().size(); i++)
            {
                m_Quests[i].Update(i == 0);
                m_LaterQuests[i].Update(i == 0);
            }
        if (m_Legend->m_Show[IconButton::ButtonTypes::ActiveQuests])
            for (size_t i = 0; i < QuestMap::Entries().size() * QuestMap::MaxMarkers; i++)
                m_ActiveQuests[i].Update(i == 0);
    }

    // The middle of what is on screen is to the left of the camera while the map is shifted.
    MapHd::Update(m_CameraPosition - glm::vec2(m_ViewShift / m_Zoom, 0.0f), m_Zoom,
                  m_CameraWidth / (2.0f * m_Zoom), m_CameraHeight / (2.0f * m_Zoom));

    m_PrevCameraPosition = m_CameraPosition;
    ClampCursorToViewport();
}

void Map::Render()
{
    m_MapBackground.Render();
    MapHd::Render(&m_ProjectionMatrix, &m_ViewMatrix);

    bool everything = SavefileIO::LoadedSavefile;
#ifdef BOTW_COMPANION
    if (MaterialLayer::Active() && !MaterialLayer::OverMap())
    {
        everything = false;
        MaterialLayer::Render();
        RenderPlayer();
    }
#endif
    if (everything)
    {
        if (m_Legend->m_Show[IconButton::ButtonTypes::HeroPath])
            RenderHeroPath();
        if (m_Legend->m_Show[IconButton::ButtonTypes::Koroks])
        {
            // Render korok paths
            for (int k = 0; k < Data::KoroksCount; k++)
            {
                // This korok has no paths
                if (m_Koroks[k].m_ObjectData->path == nullptr)
                    continue;

                // Don't render if found
                if (!m_Legend->ShouldShow(m_Koroks[k].m_Found))
                    continue;

                Data::KorokPath* path = m_Koroks[k].m_ObjectData->path;

                // 0 -> 1
                // 1 -> 2
                // 2 -> 3
                for (unsigned int p = 1; p < path->points.size(); p++)
                {
                    glm::vec2 start = path->points[p - 1] * MapScale;
                    start.y *= -1; // Flip the y coord
                    glm::vec2 end = path->points[p] * MapScale;
                    end.y *= -1;

                    float width = (1.0f / m_Zoom) * 2.0f;
                    if (m_Zoom >= 3.0f)
                        width = 0.75f;

                    m_LineRenderer->AddLine(start, end, width);
                }
            }

            m_LineRenderer->RenderLines(m_ProjectionMatrix, m_ViewMatrix);

            MapObject<Data::Korok>::Render();
        }
        // The locations under everything else: a place's name matters less than what is in it
        if (m_Legend->m_Show[IconButton::ButtonTypes::Locations])
            MapObject<Data::LocationIcon>::Render();
        // Towers and fountains over the location pins of the same places
        if (m_Legend->m_Show[IconButton::ButtonTypes::Towers])
            MapObject<Data::TowerIcon>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::GreatFairies])
            MapObject<Data::FairyIcon>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::Shrines])
            MapObject<Data::Shrine>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::Shrines] && SavefileIO::DlcShrinesAppear())
            MapObject<Data::DLCShrine>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::Hinoxes])
            MapObject<Data::Hinox>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::Taluses])
            MapObject<Data::Talus>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::Moldugas])
           MapObject<Data::Molduga>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::Lynels])
            MapObject<Data::LynelIcon>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::Walls])
            MapObject<Data::WallIcon>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::Quests])
        {
            MapObject<Data::QuestLaterIcon>::Render();
            MapObject<Data::QuestIcon>::Render();
        }
        if (m_Legend->m_Show[IconButton::ButtonTypes::ActiveQuests])
            MapObject<Data::QuestActiveIcon>::Render();
        if (m_Legend->m_Show[IconButton::ButtonTypes::EnemyCamps])
            MapObject<Data::CampIcon>::Render();
        // The chests one keeps go over the others
        if (m_Legend->m_Show[IconButton::ButtonTypes::RareChests])
        {
            MapObject<Data::MaterialChestIcon>::Render();
            MapObject<Data::WeaponChestIcon>::Render();
            MapObject<Data::ArmorChestIcon>::Render();
        }
        RenderMasterModeMarks();
        RenderSelectedObjectHighlight();
#ifdef BOTW_COMPANION
        if (MaterialLayer::Active())
            MaterialLayer::Render();
#endif

        RenderPlayer();
    }

    // zayr7: crosshair fixed at the screen center; A and R pick from here
    if (SavefileIO::LoadedSavefile && !LeftPanelOpen() && !ModalDialogOpen() && s_Crosshair.m_Texture)
    {
        s_Crosshair.m_Position = glm::vec2(m_ViewShift, 0.0f);
        s_Crosshair.Render();
    }

    // The interface, in screen coordinates. Shapes and images are drawn as they come; all the text at the end.
    glm::mat4 emptyViewMatrix(1.0);
    m_Font.m_ViewMatrix = &emptyViewMatrix;
    m_Font.BeginBatch();
#ifdef COMPANION_LOG_CARDS
    static bool measured = false;
    if (!measured && SavefileIO::LoadedSavefile)
    {
        measured = true;
        MeasureCards();
        Ui::FlushShapes();
        m_Font.BeginBatch();
    }
#endif

    if (m_Legend->m_IsOpen)
        m_Legend->Render();
    m_KorokDialog->Render();
    m_ObjectInfo->Render();

    DrawHud();
    Ui::FlushShapes();
    m_Font.RenderBatch();

    if (m_NoSavefileDialog->m_IsOpen)
        m_NoSavefileDialog->Render();
    if (m_GameRunningDialog->m_IsOpen)
        m_GameRunningDialog->Render();

    if (m_ImageViewer->IsOpen())
    {
        m_Font.m_ViewMatrix = &emptyViewMatrix;
        m_Font.BeginBatch();
        m_ImageViewer->Render(m_ProjectionMatrix);
        std::vector<Ui::Hint> hints;
        std::string context;
        BuildHints(hints, context);
        Ui::Footer(hints, context);
        Ui::FlushShapes();
        m_Font.RenderBatch();
    }

    m_Font.m_ViewMatrix = &m_ViewMatrix;
}

bool Map::IsInView(glm::vec2 position, float margin = 100.0f)
{
    // Calculate camera bounds (the map is drawn m_ViewShift pixels to the right)
    float viewLeft = m_CameraPosition.x - (m_CameraWidth / 2 + m_ViewShift) / m_Zoom - margin;
    float viewRight = m_CameraPosition.x + (m_CameraWidth / 2 - m_ViewShift) / m_Zoom + margin;
    float viewBottom = m_CameraPosition.y - (m_CameraHeight / 2) / m_Zoom - margin;
    float viewTop = m_CameraPosition.y + (m_CameraHeight / 2) / m_Zoom + margin;

    // Check if the position would be outside of view (horizontal)
    if (position.x < viewLeft || position.x > viewRight)
        return false;

    // Check if the position would be outside of view (vertical)
    if (position.y < viewBottom || position.y > viewTop)
        return false;

    return true;
}

glm::vec2 Map::MapToScreen(const glm::vec2& mapPosition)
{
    return (mapPosition - m_CameraPosition) * m_Zoom + glm::vec2(m_ViewShift, 0.0f);
}

glm::vec2 Map::ScreenToMap(const glm::vec2& screenPosition)
{
    return (screenPosition - glm::vec2(m_ViewShift, 0.0f)) / m_Zoom + m_CameraPosition;
}

void Map::Destroy()
{
    delete[] m_Koroks;
    m_Koroks = nullptr;
    delete[] m_Shrines;
    m_Shrines = nullptr;
    delete[] m_DLCShrines;
    m_DLCShrines = nullptr;
    delete[] m_Hinoxes;
    m_Hinoxes = nullptr;
    delete[] m_Taluses;
    m_Taluses = nullptr;
    delete[] m_Moldugas;
    m_Moldugas = nullptr;
    delete[] m_ArmorChests;
    m_ArmorChests = nullptr;
    delete[] m_WeaponChests;
    m_WeaponChests = nullptr;
    delete[] m_MaterialChests;
    m_MaterialChests = nullptr;
    delete[] m_Walls;
    m_Walls = nullptr;
    delete[] m_Camps;
    m_Camps = nullptr;
    delete[] m_Lynels;
    m_Lynels = nullptr;
    delete[] m_Quests;
    m_Quests = nullptr;
    delete[] m_LaterQuests;
    m_LaterQuests = nullptr;
    delete[] m_ActiveQuests;
    m_ActiveQuests = nullptr;
    delete[] m_Towers;
    m_Towers = nullptr;
    delete[] m_Fairies;
    m_Fairies = nullptr;
    delete[] m_Locations;
    m_Locations = nullptr;

    delete m_Legend;
    m_Legend = nullptr;
    delete m_NoSavefileDialog;
    m_NoSavefileDialog = nullptr;
    delete m_GameRunningDialog;
    m_GameRunningDialog = nullptr;
    delete m_KorokDialog;
    m_KorokDialog = nullptr;
    delete m_ObjectInfo;
    m_ObjectInfo = nullptr;
    delete m_ImageViewer;
    m_ImageViewer = nullptr;
    delete m_LineRenderer;
    m_LineRenderer = nullptr;
    delete s_HeroPathLines;
    s_HeroPathLines = nullptr;
#ifdef BOTW_COMPANION
    MaterialLayer::Destroy();
#endif
    Ui::Destroy();

    m_Font.Destroy();
    MapHd::Destroy(); // before the background, whose Destroy also deletes the shared textured-quad shader
    m_MapBackground.Destroy();
    s_PlayerMarker.Destroy();
    s_Crosshair.Destroy();
}

static void FocusObject(const MapEntry& target)
{
#ifdef BOTW_COMPANION
    s_Stack.clear();
#endif
    Map::m_TargetCameraPosition = target.position;
    Map::m_CursorPosition = target.position;
    Map::m_HasTargetCameraPosition = true;
    Map::m_CursorFollowsTarget = true;
    OpenObject(target);
}

bool Map::OpenNearestObject(const glm::vec2& mapPosition)
{
    std::vector<MapEntry> entries;
    CollectObjects(entries);
    const int best = ObjectAt(entries, mapPosition);
    if (best < 0)
        return false;
#ifdef BOTW_COMPANION
    // The others shown that this icon covers or that cover it, nearest first
    const float radius = IconScale::ForZoom(m_Zoom) * StackTexturePixels;
    std::vector<std::pair<float, int>> near;
    for (int i = 0; i < static_cast<int>(entries.size()); ++i)
    {
        const MapEntry& entry = entries[i];
        if (i == best || !entry.visible || !m_Legend->ShouldShow(*entry.found && !entry.pending))
            continue;
        const float distance = glm::distance(entry.position, entries[best].position);
        if (distance <= radius)
            near.push_back({distance, i});
    }
    std::stable_sort(near.begin(), near.end(),
                     [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first < b.first; });
    s_Stack.clear();
    s_StackRank = 0;
    if (!near.empty())
    {
        s_Stack.push_back({entries[best].type, entries[best].hash, entries[best].position});
        for (const auto& item : near)
            s_Stack.push_back({entries[item.second].type, entries[item.second].hash, entries[item.second].position});
    }
#endif
    OpenObject(entries[best]);
    return true;
}

#ifdef BOTW_COMPANION
namespace
{
    // The open card is that of this member of the stack
    bool IsOpenCard(const StackMember& member)
    {
        if (Map::m_KorokDialog->m_IsOpen)
            return member.type == Data::ObjectType::Korok && Map::m_KorokDialog->m_KorokIndex >= 0 &&
                   Map::m_KorokDialog->m_KorokIndex < Data::KoroksCount &&
                   Data::Koroks[Map::m_KorokDialog->m_KorokIndex].hash == member.hash;
        return Map::m_ObjectInfo->m_IsOpen && Map::m_ObjectInfo->m_Type == member.type &&
               Map::m_ObjectInfo->m_CompletionHash == member.hash &&
               Map::m_ObjectInfo->GetMapPosition() == member.position;
    }

    bool StackShown()
    {
        return s_Stack.size() > 1 && s_StackRank < static_cast<int>(s_Stack.size()) && IsOpenCard(s_Stack[s_StackRank]);
    }
}

void Map::StepStack(int step)
{
    if (!StackShown())
        return;
    const int count = static_cast<int>(s_Stack.size());
    const int rank = ((s_StackRank + step) % count + count) % count;
    std::vector<MapEntry> entries;
    CollectObjects(entries);
    for (const MapEntry& entry : entries)
    {
        const StackMember& member = s_Stack[rank];
        if (entry.type == member.type && entry.hash == member.hash && entry.position == member.position)
        {
            s_StackRank = rank;
            OpenObject(entry); // the camera stays: they are at the same spot
            return;
        }
    }
    s_Stack.clear(); // the save was read again and that one is gone
}
#endif

void Map::MarkSelectedObjectFound()
{
    if (!m_ObjectInfo->m_IsOpen || m_ObjectInfo->m_Found == nullptr || *m_ObjectInfo->m_Found || !CanMarkByHand() ||
        !MarkedByHand(m_ObjectInfo->m_Type))
        return;
    *m_ObjectInfo->m_Found = true;
    if (ManualProgress::MarkFound(CurrentProgressContext(), m_ObjectInfo->m_Type, m_ObjectInfo->m_CompletionHash))
        ManualProgress::Flush();
    Ui::Toast(Localization::Get(Localization::Text::ToastMarked));
}

void Map::FocusMissing(int step)
{
    if (!SavefileIO::LoadedSavefile)
        return;

    std::vector<MapEntry> entries;
    CollectObjects(entries);
    std::vector<Navigation::Candidate> candidates;
    candidates.reserve(entries.size());
    for (const MapEntry& entry : entries)
        candidates.push_back({{entry.position.x, entry.position.y}, entry.visible, *entry.found && !entry.pending});

    // Distances from Link when the save has a position, otherwise from where the camera was at the
    // first press, until the map is moved by hand.
    const bool cameraMoved = !m_HasTargetCameraPosition && glm::distance(m_CameraPosition, s_NextMissingTarget) > 1.0f;
    if (HasPlayerPosition())
        s_NextMissingOrigin = PlayerMapPosition();
    else if (!s_NextMissingActive || cameraMoved)
        s_NextMissingOrigin = m_CameraPosition;

    const std::vector<int> nearest = Navigation::NearestByDistance(
        candidates, {s_NextMissingOrigin.x, s_NextMissingOrigin.y}, true, NextMissingCount);
    if (nearest.empty())
    {
        s_NextMissingActive = false;
        Ui::Toast(Localization::Get(Localization::Text::ToastNothingMissing), true);
        return;
    }

    // Same five as before: step to the next (ZR) or previous (ZL) one, wrapping around. A different list
    // (filters changed, save reloaded, an object marked as found, another origin) starts from the nearest.
    const int count = static_cast<int>(nearest.size());
    if (s_NextMissingActive && nearest == s_NextMissingList)
        s_NextMissingRank = ((s_NextMissingRank + step) % count + count) % count;
    else
        s_NextMissingRank = 0;
    s_NextMissingList = nearest;
    s_NextMissingActive = true;

    const MapEntry& target = entries[nearest[s_NextMissingRank]];
    s_NextMissingTarget = target.position;
    FocusObject(target);
}

void Map::FocusNearestToCenter()
{
    if (!SavefileIO::LoadedSavefile)
        return;

    std::vector<MapEntry> entries;
    CollectObjects(entries);
    std::vector<Navigation::Candidate> candidates;
    candidates.reserve(entries.size());
    for (const MapEntry& entry : entries)
        candidates.push_back({{entry.position.x, entry.position.y}, entry.visible, *entry.found && !entry.pending});

    const std::vector<int> nearest = Navigation::NearestByDistance(
        candidates, {m_CameraPosition.x, m_CameraPosition.y}, true, 1);
    if (nearest.empty())
    {
        Ui::Toast(Localization::Get(Localization::Text::ToastNothingMissing), true);
        return;
    }

    s_NextMissingActive = false; // the next ZR starts again from the nearest to Link
    FocusObject(entries[nearest[0]]);
}

#ifdef BOTW_COMPANION
void Map::ShowMaterial(uint32_t item, const std::string& name, const std::string& amount, const std::string& picture)
{
    if (!MaterialLayer::Show({item, name, amount, picture}, HasPlayerPosition() ? PlayerMapPosition() : m_CameraPosition))
        return;
    BeginTrip();
    CloseInfoPanels();
    m_Legend->m_IsOpen = false;
    s_NextMissingActive = false;
    GoToMaterial(true);
}

void Map::ShowAreas(const std::vector<MaterialLayer::Material>& materials)
{
    const auto start = std::chrono::steady_clock::now();
    if (!MaterialLayer::ShowAreas(materials, HasPlayerPosition() ? PlayerMapPosition() : m_CameraPosition))
        return;
    const long long took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    Log("MAP: best areas for " + std::to_string(materials.size()) + " materials, found in " + std::to_string(took) + " ms");
    BeginTrip();
    CloseInfoPanels();
    m_Legend->m_IsOpen = false;
    s_NextMissingActive = false;
    GoToMaterial(true);
}
#endif

#ifdef BOTW_COMPANION
void Map::ShowArmor(const std::string& name, const std::string& picture, const std::vector<glm::vec2>& worldPoints,
                    const std::vector<std::string>& texts)
{
    const glm::vec2 from = HasPlayerPosition() ? PlayerMapPosition() : m_CameraPosition;
    std::vector<MapEntry> entries;
    CollectObjects(entries);
    std::vector<MaterialLayer::PlaceSet> sets;
    for (size_t i = 0; i < worldPoints.size() && i < texts.size(); ++i)
    {
        MaterialLayer::Place place = {glm::vec2(worldPoints[i].x, -worldPoints[i].y) * MapScale, 0, 0, 0, ""};
        const auto starts = [&](const char* kind) { return texts[i].compare(0, std::char_traits<char>::length(kind), kind) == 0; };
        // The object it is in, on the very spot: a special chest (the nearest: some stand together), the shrine, or the
        // quest of that name
        float nearest = 5.0f * MapScale;
        for (const MapEntry& entry : entries)
        {
            const bool same = (starts("Chest") && entry.type == Data::ObjectType::SpecialChest) ||
                              (starts("Shrine chest") && entry.type == Data::ObjectType::Shrine) ||
                              (starts("Quest") && entry.type == Data::ObjectType::Quest && !entry.name->empty() &&
                               texts[i].size() > entry.name->size() &&
                               texts[i].compare(texts[i].size() - entry.name->size(), entry.name->size(), *entry.name) == 0);
            const float distance = glm::distance(entry.position, place.at);
            if (!same || distance > nearest)
                continue;
            nearest = distance;
            place.type = static_cast<int>(entry.type);
            place.hash = entry.hash;
        }
        sets.push_back({name, std::string(), texts[i], {place}, false});
    }
    std::stable_sort(sets.begin(), sets.end(), [&](const MaterialLayer::PlaceSet& a, const MaterialLayer::PlaceSet& b) {
        return glm::distance(a.places[0].at, from) < glm::distance(b.places[0].at, from);
    });
    if (!MaterialLayer::ShowPlaces(sets, {picture}, 0, true, from))
        return;
    BeginTrip();
    m_Legend->m_IsOpen = false;
    s_NextMissingActive = false;
    GoToMaterial(true);
}

void Map::ShowBosses(const std::vector<Boss>& bosses, int first)
{
    std::vector<std::string> pictures;
    std::vector<MaterialLayer::PlaceSet> sets;
    MaterialLayer::PlaceSet all = {"Missing mini-bosses", std::string(), "Never defeated", {}, false};
    int shown = -1;
    for (size_t i = 0; i < bosses.size(); ++i)
    {
        const int picture = static_cast<int>(pictures.size());
        pictures.push_back(bosses[i].picture);
        bool never = false;
        const std::vector<MiniBosses::Place> places = MiniBosses::Places(bosses[i].actor, never);
        if (places.empty())
            continue;
        MaterialLayer::PlaceSet set = {bosses[i].name, bosses[i].amount, never ? "Never defeated" : "Alive now", {},
                                       places[0].hash == 0 && places[0].shrine.empty()};
        for (const MiniBosses::Place& place : places)
            set.places.push_back({place.at, picture, static_cast<int>(place.type), place.hash, place.shrine});
        if (never)
            all.places.insert(all.places.end(), set.places.begin(), set.places.end());
        if (static_cast<int>(i) == first)
            shown = static_cast<int>(sets.size());
        sets.push_back(set);
    }
    // After the enemies, so that ZL and ZR go through them in the order of EXP
    if (!all.places.empty())
        sets.push_back(all);
    if (!MaterialLayer::ShowPlaces(sets, pictures, std::max(0, shown), false,
                                   HasPlayerPosition() ? PlayerMapPosition() : m_CameraPosition))
        return;
    BeginTrip();
    CloseInfoPanels();
    m_Legend->m_IsOpen = false;
    s_NextMissingActive = false;
    GoToMaterial(true);
}

bool Map::TakeTripBack()
{
    const bool back = s_Trip.back;
    s_Trip.back = false;
    return back;
}

void Map::ForgetTrip()
{
    s_Trip.on = s_Trip.back = false;
    if (!MaterialLayer::OverMap())
        return;
    MaterialLayer::Close();
    if (s_HasPlaceCard && IsOpenCard(s_PlaceCard))
        CloseInfoPanels();
}
#endif

void Map::CloseInfoPanels()
{
    if (m_ImageViewer != nullptr)
        m_ImageViewer->Close();
    if (m_KorokDialog != nullptr)
        m_KorokDialog->SetOpen(false);
    if (m_ObjectInfo != nullptr)
        m_ObjectInfo->SetOpen(false);
    if (m_Legend != nullptr)
        m_Legend->m_IsOpen = false;
}

void Map::ClampCursorToViewport()
{
    // zayr7: the cursor is always the screen center (the crosshair)
    m_CursorPosition = m_CameraPosition;
}

void Map::Sync()
{
    // Nothing can change while this app is open unless a game runs behind it.
    if (!SavefileIO::LoadedSavefile || !SavefileIO::GameIsRunning)
        return;

    using Localization::Text;
    const int before = CountFound();
    // The Lynels one by one: the Blood Moon brings them back, so their total can also go down
    std::vector<bool> lynelsBefore;
    for (int i = 0; i < Data::LynelsCount; ++i)
        lynelsBefore.push_back(m_Lynels[i].m_Found);
    // The card of a quest in progress closes when the quest has ended in the game (0.2.8: it turned into "Not taken
    // yet", with the ring where the marker was)
    const int stepBefore = m_ObjectInfo->m_IsOpen ? m_ObjectInfo->QuestStep() : -1;
    if (!SavefileIO::LoadGamesave(m_LoadMasterMode, false, true))
        return;
    m_LoadMasterMode = SavefileIO::MasterModeFileLoaded;
    UpdateMapObjects(false);
    if (stepBefore >= 0 && m_ObjectInfo->m_IsOpen && m_ObjectInfo->QuestStep() < 0)
        m_ObjectInfo->SetOpen(false);

    if (SavefileIO::GameIsRunning && !SavefileIO::LiveSynced)
    {
        Ui::Toast(Localization::Get(Text::ToastSyncFailed) + ": " + SavefileIO::CurrentState.liveMessage, true);
        return;
    }
    int added = CountFound() - before;
    for (int i = 0; i < Data::LynelsCount; ++i)
        added += m_Lynels[i].m_Found && !lynelsBefore[i];
    if (added > 0)
        Ui::Toast(Localization::Get(Text::ToastSynced) + ": " + std::to_string(added) + " " + Localization::Get(Text::NewSince));
    else
        Ui::Toast(Localization::Get(Text::ToastNoChange));
}

// zayr31: in the words and the date of BotW Compendium (SwitchStyle). The date was the local time of the save's
// seconds ("24 Nov 13:11" for a save of 16:11 on a console three hours behind UTC): the game writes its local time as
// if it were UTC, so it is read as UTC.
std::string Map::SourceText(glm::vec3& dotColor, bool& hasDot, bool brief)
{
    hasDot = false;
    if (!SavefileIO::LoadedSavefile)
        return std::string();
    const SwitchStyle::Source source = SavefileIO::LiveSynced ? SwitchStyle::Source::Live
                                     : SavefileIO::GameIsRunning ? SwitchStyle::Source::Copy : SwitchStyle::Source::Save;
    return SwitchStyle::SourceText(source, SavefileIO::CurrentState.saveTime,
#ifdef BOTW_COMPANION
                                   false, // the header has the mark
#else
                                   m_LoadMasterMode,
#endif
                                   brief, dotColor, hasDot);
}

std::string Map::NearestRankText()
{
#ifdef BOTW_COMPANION
    if (!StackShown())
        return std::string();
    return std::to_string(s_StackRank + 1) + " " + Localization::Get(Localization::Text::Of) + " " +
           std::to_string(s_Stack.size());
#endif
    glm::vec2 selected;
    if (!s_NextMissingActive || !SelectedObjectPosition(selected) || selected != s_NextMissingTarget)
        return std::string();
    return Localization::Get(Localization::Text::NextMissing) + " " + std::to_string(s_NextMissingRank + 1) + " " +
           Localization::Get(Localization::Text::Of) + " " + std::to_string(s_NextMissingList.size());
}

bool Map::IsManuallyMarked(Data::ObjectType type, uint32_t hash)
{
    return !ProgressIsCurrent() && ManualProgress::IsMarkedFound(CurrentProgressContext(), type, hash);
}

TexturedQuad Map::m_MapBackground;
Font Map::m_Font;
LineRenderer* Map::m_LineRenderer;

float Map::m_Zoom = Map::m_DefaultZoom;
float Map::m_ViewShift = 0.0f;
glm::mat4 Map::m_ProjectionMatrix = glm::mat4(1.0f);
glm::mat4 Map::m_ViewMatrix = glm::mat4(1.0f);

glm::vec2 Map::m_CameraPosition = glm::vec2(0.0f, 0.0f);
glm::vec2 Map::m_PrevCameraPosition;

int Map::m_PrevTouchCount = 0;
glm::vec2 Map::m_PrevTouchPosition;
glm::vec2 Map::m_StartDragPos;
bool Map::m_IsDragging = false;
bool Map::m_ShouldExit = false;
bool Map::m_LoadMasterMode = false;
glm::vec2 Map::m_CursorPosition(0.0f);
glm::vec2 Map::m_TargetCameraPosition(0.0f);
bool Map::m_HasTargetCameraPosition = false;
bool Map::m_CursorFollowsTarget = false;

PadState* Map::m_Pad;
MapObject<Data::Korok>* Map::m_Koroks;
MapObject<Data::Shrine>* Map::m_Shrines;
MapObject<Data::DLCShrine>* Map::m_DLCShrines;
MapObject<Data::Hinox>* Map::m_Hinoxes;
MapObject<Data::Talus>* Map::m_Taluses;
MapObject<Data::Molduga>* Map::m_Moldugas;
MapObject<Data::ArmorChestIcon>* Map::m_ArmorChests;
MapObject<Data::WeaponChestIcon>* Map::m_WeaponChests;
MapObject<Data::MaterialChestIcon>* Map::m_MaterialChests;
MapObject<Data::WallIcon>* Map::m_Walls;
MapObject<Data::CampIcon>* Map::m_Camps;
std::vector<const Data::Chest*> Map::m_CampChests;
MapObject<Data::LynelIcon>* Map::m_Lynels;
MapObject<Data::QuestIcon>* Map::m_Quests;
MapObject<Data::QuestLaterIcon>* Map::m_LaterQuests;
MapObject<Data::QuestActiveIcon>* Map::m_ActiveQuests;
MapObject<Data::TowerIcon>* Map::m_Towers;
MapObject<Data::FairyIcon>* Map::m_Fairies;
const Data::Location* Map::m_TowerLocations[Map::TowerCount];
const Data::Location* Map::m_FairyLocations[Map::FairyCount];
MapObject<Data::LocationIcon>* Map::m_Locations;

Legend* Map::m_Legend;
KorokDialog* Map::m_KorokDialog;
ObjectInfo* Map::m_ObjectInfo;
ImageViewer* Map::m_ImageViewer;
Dialog* Map::m_NoSavefileDialog;
Dialog* Map::m_GameRunningDialog;
