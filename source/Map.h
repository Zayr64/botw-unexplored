#pragma once

#include "Graphics/Texture2D.h"
#include "Graphics/Mesh.hpp"
#include "Graphics/Shader.h" 
#include "Graphics/Font.h"
#include "Graphics/Quad.h"

#include <glm/vec2.hpp>
#include <glm/mat4x4.hpp>

#include <string>
#include <vector>

#include <switch.h>

#include "Chests.h"
#include "Data.h"
#include "Lynels.h"
#include "Walls.h"
#include "LocationState.h"
#include "MaterialLayer.h"
#include "QuestMap.h"

template <typename T> class MapObject;

class Legend;
class Dialog;
class LineRenderer;
class KorokDialog;
class ObjectInfo;
class ImageViewer;

namespace Map
{
    bool Init();

    // recenter: move the map to where Link is (the first time a save is shown).
    void UpdateMapObjects(bool recenter = true);
    bool OpenNearestObject(const glm::vec2& mapPosition);
    void CloseInfoPanels();
    void MarkSelectedObjectFound();
    void FocusMissing(int step); // +1: next of the nearest missing objects, -1: previous
    void FocusNearestToCenter(); // the missing object nearest to the screen center
    void StepStack(int step); // the companion: +1/-1 through the icons over the one whose card is open
#ifdef BOTW_COMPANION
    // Where a piece of armor is got, from the Armor tab (A): pins over the map, the one nearest Link in the middle, with
    // the card of the chest, shrine or quest there open (0.2.17). `worldPoints` are x and z, `texts` "Chest · Lake Tower".
    void ShowArmor(const std::string& name, const std::string& picture, const std::vector<glm::vec2>& worldPoints,
                   const std::vector<std::string>& texts);
    // The mini-bosses never defeated and the Lynels alive now, from EXP (0.2.17), alone on the map and by type.
    // `first`: the one of `bosses` to show; -1 for all the missing ones together.
    struct Boss
    {
        std::string actor;
        std::string name;
        std::string amount;
        std::string picture;
    };
    void ShowBosses(const std::vector<Boss>& bosses, int first);
    // The places of a material alone on the map, from the Reserve (A, 0.2.15), the nearest to Link in the middle.
    void ShowMaterial(uint32_t item, const std::string& name, const std::string& amount, const std::string& picture);
    // The areas with the most of these materials together (0.2.16)
    void ShowAreas(const std::vector<MaterialLayer::Material>& materials);
    // All of these are a trip from a tab (0.2.17): B goes back to it, with the map as it was. True once per B.
    bool TakeTripBack();
    void ForgetTrip(); // the section was changed by hand: B is the map's again
#endif
    void ClampCursorToViewport();

    // Reads the progress again: from the running game (opened from the Album) or from the save.
    void Sync();
    // Where the progress shown comes from ("Live from the game", "Save backup - 07 Nov 17:21"...).
    std::string SourceText(glm::vec3& dotColor, bool& hasDot, bool brief = false);
    // "Nearest missing 2 of 5" while the open card is one of the nearest to Link (ZL/ZR); empty otherwise.
    std::string NearestRankText();
    // Found only because the user marked it (the save shown is an old backup).
    bool IsManuallyMarked(Data::ObjectType type, uint32_t hash);

    // The map is drawn shifted to the right while the legend or a card covers the left of the screen.
    glm::vec2 MapToScreen(const glm::vec2& mapPosition);
    glm::vec2 ScreenToMap(const glm::vec2& screenPosition);

    void Update();
    void Render();

    bool IsInView(glm::vec2 position, float margin);

    void Destroy();

    // Compatibility with out-of-tree callers that still use the historical typo.
    inline void Destory() { Destroy(); }

    const float m_DefaultZoom = 0.125f * 2;
    const float m_CameraWidth = 1280.0f;
    const float m_CameraHeight = 720.0f;
    const float m_ScreenLeft = -m_CameraWidth / 2.0f;
    const float m_ScreenRight = m_CameraWidth / 2.0f;
    const float m_ScreenTop = m_CameraHeight / 2.0f;
    const float m_ScreenBottom = -m_CameraHeight / 2.0f;

    extern TexturedQuad m_MapBackground;

    extern Font m_Font;
    extern LineRenderer* m_LineRenderer;

    extern TexturedQuad m_MasterModeIcon; 

    extern float m_Zoom;
    extern float m_ViewShift; // pixels

    extern glm::mat4 m_ProjectionMatrix;
    extern glm::mat4 m_ViewMatrix;

    extern glm::vec2 m_CameraPosition;
    extern glm::vec2 m_PrevCameraPosition;

    extern int m_PrevTouchCount;
    extern glm::vec2 m_PrevTouchPosition;
    extern glm::vec2 m_StartDragPos;
    extern bool m_IsDragging;
    extern bool m_ShouldExit;
    extern bool m_LoadMasterMode;
    extern glm::vec2 m_CursorPosition;
    extern glm::vec2 m_TargetCameraPosition;
    extern bool m_HasTargetCameraPosition;
    extern bool m_CursorFollowsTarget;

    extern PadState* m_Pad;

    extern MapObject<Data::Korok>* m_Koroks;
    extern MapObject<Data::Shrine>* m_Shrines;
    extern MapObject<Data::DLCShrine>* m_DLCShrines;
    extern MapObject<Data::Hinox>* m_Hinoxes;
    extern MapObject<Data::Talus>* m_Taluses;
    extern MapObject<Data::Molduga>* m_Moldugas;
    extern MapObject<Data::ArmorChestIcon>* m_ArmorChests;       // one per entry of Data::ArmorChests
    extern MapObject<Data::WeaponChestIcon>* m_WeaponChests;     // one per entry of Data::WeaponChests
    extern MapObject<Data::MaterialChestIcon>* m_MaterialChests; // one per entry of Data::MaterialChests
    extern MapObject<Data::WallIcon>* m_Walls;                 // one per entry of Data::Walls
    extern MapObject<Data::CampIcon>* m_Camps;                 // one per entry of m_CampChests
    extern std::vector<const Data::Chest*> m_CampChests;       // the chests of the enemy camps, of the four tables
    extern MapObject<Data::LynelIcon>* m_Lynels;               // one per entry of Data::Lynels
    // One per entry of QuestMap::Entries() in each: the quests that can be taken now, and those that wait for
    // something first (each quest shows in one of the two).
    extern MapObject<Data::QuestIcon>* m_Quests;
    extern MapObject<Data::QuestLaterIcon>* m_LaterQuests;
    // QuestMap::MaxMarkers per entry of QuestMap::Entries(): where each quest in progress leads now (the markers of
    // its current step in the game, or where it was taken).
    extern MapObject<Data::QuestActiveIcon>* m_ActiveQuests;

    extern MapObject<Data::LocationIcon>* m_Locations; // one per entry of Data::Locations
    // The 15 towers, and the 4 Great Fairy fountains with the spring of the horse god (asked for by the user,
    // zayr29: it sleeps and wakes the same way), in the order of LocationState::Table(); found once activated or
    // awakened.
    constexpr int TowerCount = 15;
    constexpr int FairyCount = 5;
    extern MapObject<Data::TowerIcon>* m_Towers;
    extern MapObject<Data::FairyIcon>* m_Fairies;
    extern const Data::Location* m_TowerLocations[TowerCount];
    extern const Data::Location* m_FairyLocations[FairyCount];

    extern Legend* m_Legend;
    extern KorokDialog* m_KorokDialog;
    extern ObjectInfo* m_ObjectInfo;
    extern ImageViewer* m_ImageViewer;
    extern Dialog* m_NoSavefileDialog;
    extern Dialog* m_GameRunningDialog;
};
