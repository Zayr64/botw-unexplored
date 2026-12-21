#pragma once

#include <string>

#include "Chests.h"
#include "HinoxWeapons.h"
#include "QuestMap.h"
#include "ObjectTypes.h"
#include "Graphics/Quad.h"

class ObjectInfo
{
public:
    ObjectInfo();
    // `chest`: for a chest, its group (the title) and what it holds (shown at once, since zayr19).
    // `quest`: for a quest, its kind, name, place and description.
    void SetObject(Data::ObjectType type, uint32_t completionHash, const glm::vec2& mapPosition,
                   const std::string& name, bool* found, const Data::Chest* chest = nullptr,
                   const QuestMap::Entry* quest = nullptr);
    void SetOpen(bool open);
    void Render();
    bool IsPositionOn(const glm::vec2& position) const;
    glm::vec2 GetMapPosition() const;
    // A quest's step in progress as the save says now, -1 when not taken or done (or not a quest)
    int QuestStep() const;
    ~ObjectInfo();

    bool m_IsOpen = false;
    Data::ObjectType m_Type = Data::ObjectType::Korok;
    uint32_t m_CompletionHash = 0;
    bool* m_Found = nullptr;
#ifdef COMPANION_LOG_CARDS
    // The measurement of every card (Map::MeasureCards): the state forced on it, and where its content ended
    static int s_ForceStep;      // -99: as the save says; -1: not taken; k: in progress at step k
    static bool s_ForceNoMarker; // a step in progress without the game's marker (the card says more)
    static bool s_ForceNote;     // a chest's note, as if its flag were not set yet
#endif
    float m_LastBottom = 0.0f; // where the content ended when last drawn: the block's bottom for touches

private:
    TexturedQuad* m_Icon = nullptr;
    TexturedQuad* m_Picture = nullptr; // what a chest holds (0.2.3), from the Compendium's icons on the SD
#ifdef BOTW_COMPANION
    // What hangs from a Hinox (0.2.14): indexes into Data::HinoxWeaponTable, -1 for none, and their pictures, from the
    // same icons; nullptr for those the SD does not have
    void SetWeapons(const int (&weapons)[Data::HinoxMostWeapons]);
    int m_Weapons[Data::HinoxMostWeapons] = {-1, -1, -1};
    TexturedQuad* m_WeaponPictures[Data::HinoxMostWeapons] = {};
#endif
    const Data::Chest* m_Chest = nullptr;
    const QuestMap::Entry* m_Quest = nullptr;
    glm::vec2 m_MapPosition = glm::vec2(0.0f);
    std::string m_Name;
};
