#include "ObjectInfo.h"

#include <unistd.h>

#include "BossTypes.h"
#include "Graphics/ShapeBatch.h"
#include "HiddenShrines.h"
#include "HinoxWeapons.h"
#include "Localization.h"
#include "Legend.h"
#include "Lynels.h"
#include "Map.h"
#include "ObjectModel.h"
#include "SavefileIO.h"
#include "ShrineFlags.h"
#include "ShrineTexts.h"
#include "Ui.h"

#ifdef COMPANION_LOG_CARDS
int ObjectInfo::s_ForceStep = -99;
bool ObjectInfo::s_ForceNoMarker = false;
bool ObjectInfo::s_ForceNote = false;
#endif

ObjectInfo::ObjectInfo()
{
}

void ObjectInfo::SetObject(Data::ObjectType type, uint32_t completionHash, const glm::vec2& mapPosition,
                           const std::string& name, bool* found, const Data::Chest* chest, const QuestMap::Entry* quest)
{
    m_Chest = chest;
    m_Quest = quest;
    m_Type = type;
    m_CompletionHash = completionHash;
    m_MapPosition = mapPosition;
    m_Name = name;
    m_Found = found;

    delete m_Icon;
    m_Icon = nullptr;
    delete m_Picture;
    m_Picture = nullptr;
    // A chest's item: its picture, when the SD has it (the BotW Compendium's icons; gen_companion_icons.py adds the
    // chests' items to them)
    if (chest != nullptr && chest->item < Data::ChestItemActorsCount && Data::ChestItemActors[chest->item][0] != '\0')
    {
        const std::string path = std::string("sdmc:/switch/botw-compendium/icons/items/") + Data::ChestItemActors[chest->item] +
                                 ".png";
        if (access(path.c_str(), R_OK) == 0)
        {
            m_Picture = new TexturedQuad();
            m_Picture->Create(path);
        }
    }
    // A chest shows the icon of its group (that of an enemy camp, when picked as a camp, the camp's); a quest in
    // progress, the icon of those
    const bool questActive = quest != nullptr &&
        QuestMap::CurrentStep(*quest, [](uint32_t hash) { return SavefileIO::IsProgressFlagSet(hash); }) >= 0;
    const char* iconPath = chest != nullptr && type == Data::ObjectType::SpecialChest
                               ? Data::IconOf(Data::GroupOf(chest->contents))
                           : questActive    ? "romfs:/questactive.png"
                                            : ObjectModel::GetMetadata(type).iconPath;
    if (iconPath[0] != '\0')
    {
        m_Icon = new TexturedQuad();
        m_Icon->Create(iconPath);
    }
}

#ifdef BOTW_COMPANION
void ObjectInfo::SetWeapons(const int (&weapons)[Data::HinoxMostWeapons])
{
    for (int i = 0; i < Data::HinoxMostWeapons; ++i)
    {
        if (weapons[i] == m_Weapons[i])
            continue;
        m_Weapons[i] = weapons[i];
        delete m_WeaponPictures[i];
        m_WeaponPictures[i] = nullptr;
        if (weapons[i] < 0)
            continue;
        const std::string path = std::string("sdmc:/switch/botw-compendium/icons/items/") +
                                 Data::HinoxWeaponTable[weapons[i]].actor + ".png";
        if (access(path.c_str(), R_OK) == 0)
        {
            m_WeaponPictures[i] = new TexturedQuad();
            m_WeaponPictures[i]->Create(path);
        }
    }
}
#endif

void ObjectInfo::SetOpen(bool open)
{
    if (open)
        Map::CloseInfoPanels();
    m_IsOpen = open;
    if (open)
        Map::m_Legend->m_IsOpen = false;
}

void ObjectInfo::Render()
{
    if (!m_IsOpen)
        return;

    using Localization::Text;
    const bool found = m_Found && *m_Found;
    const bool isShrine = m_Type == Data::ObjectType::Shrine || m_Type == Data::ObjectType::DLCShrine;

    const size_t mark = Ui::CardBegin();
    // The title of a chest is its group, which the legend shows as one category; that of a quest, its kind
    const std::string questTitle = m_Quest == nullptr ? std::string()
        : Localization::Get(m_Quest->main ? Text::MainQuestTitle
                            : m_Quest->shrine ? Text::ShrineQuestTitle : Text::SideQuestTitle) +
              (m_Quest->dlc ? " (DLC)" : "");
    const auto isSet = [](uint32_t hash) { return SavefileIO::IsProgressFlagSet(hash); };
#ifdef COMPANION_LOG_CARDS
    int questStep = m_Quest != nullptr ? QuestMap::CurrentStep(*m_Quest, isSet) : -1;
    if (m_Quest != nullptr && s_ForceStep != -99)
        questStep = s_ForceStep;
#else
    const int questStep = m_Quest != nullptr ? QuestMap::CurrentStep(*m_Quest, isSet) : -1;
#endif
    const std::string& title = m_Quest != nullptr ? questTitle
        : m_Type == Data::ObjectType::SpecialChest && m_Chest != nullptr
        ? Localization::Get(static_cast<Text>(static_cast<int>(Text::ArmorChests) +
                                              static_cast<int>(Data::GroupOf(m_Chest->contents))))
        : Localization::GetObjectTypeName(m_Type);

    // A chest's name is what it holds ("Bomb Arrow x10"); until zayr18 it was hidden behind two presses of A.
    // That of a Hinox or a Talus is its type (zayr39).
    const Data::BossType boss = m_Type == Data::ObjectType::Hinox || m_Type == Data::ObjectType::Talus
        ? Data::FindBossType(m_CompletionHash, Map::m_LoadMasterMode) : Data::BossType::Count;
    // So is a Lynel's.
    const Data::Lynel* lynel = m_Type == Data::ObjectType::Lynel ? Data::FindLynel(m_CompletionHash) : nullptr;
    const std::string name = m_Chest != nullptr && m_Chest->item < Data::ChestItemNamesCount
        ? std::string(Data::ChestItemNames[m_Chest->item])
        : boss != Data::BossType::Count
        ? Localization::Get(static_cast<Text>(static_cast<int>(Text::RedHinox) + static_cast<int>(boss)))
        : lynel != nullptr
        ? Localization::Get(static_cast<Text>(
              static_cast<int>(Text::RedLynel) +
              static_cast<int>(Data::LynelTypeAt(*lynel, SavefileIO::CurrentState.enemyLevel, Map::m_LoadMasterMode)))) : m_Name;
    // In the block the name is in the header, under the type; in the column, under the header
    float top = Ui::CardBlock ? Ui::CardHeaderNamed(m_Icon, 40.0f, title, name, Map::NearestRankText())
                              : Ui::CardHeader(m_Icon, 40.0f, title, Map::NearestRankText());
    // 0.2.3: a chest's item in a picture, as in the game's pouch. In the block it stays in the body, the icon of the
    // group in the header as in every card (the user, 03/12, over the picture in the icon's place).
    const bool hasPicture = !name.empty() && m_Picture && m_Picture->m_Texture && m_Picture->m_Texture->m_Height > 0;
    if (Ui::CardBlock && hasPicture)
        top = Ui::CardPicture(m_Picture, top) - 6.0f;
    else if (hasPicture)
        top = Ui::PictureAndName(m_Picture, top, name) - 6.0f;
    else if (!Ui::CardBlock && !name.empty())
        top = Ui::Paragraph(top, name, 0.50f, Ui::Colors::Gold) - 6.0f;
    // A shrine's trial, under its name as at its entrance (0.2.5, shrines.txt)
    if (isShrine)
        if (const ShrineTexts::Entry* texts = ShrineTexts::Find(m_CompletionHash))
            if (!texts->trial.empty())
                top = Ui::Paragraph(top + 2.0f, texts->trial, Ui::CardText, Ui::Colors::Text) - 4.0f;

    if ((m_Chest != nullptr && (m_Chest->flags & Data::ChestMasterModeOnly)) || (lynel != nullptr && lynel->masterMode))
        top = Ui::MasterModeRow(top);

    // What was done and what is left, one line each
    if (m_Quest != nullptr && questStep >= 0)
    {
        // In progress: the quest log's text for the step it is at. The map shows where the game's own marker points;
        // with none (a few steps), where the quest was taken, and only then is the quest's place that of the balloon
        top = Ui::StatusRow(top, Localization::Get(Text::QuestInProgress), Ui::Colors::Warn, false);
        const std::string& stepText = m_Quest->steps[questStep].text;
        if (!stepText.empty())
            top = Ui::Paragraph(top - 2.0f, stepText, Ui::CardText, Ui::Colors::Text);
#ifdef COMPANION_LOG_CARDS
        if (s_ForceNoMarker || QuestMap::ActiveMarkers(*m_Quest, questStep, isSet).empty())
#else
        if (QuestMap::ActiveMarkers(*m_Quest, questStep, isSet).empty())
#endif
        {
            top = Ui::Paragraph(top - 2.0f, Localization::Get(Text::QuestNoMarker), Ui::CardSmall, Ui::Colors::TextDim);
            if (!m_Quest->location.empty())
                top = Ui::Paragraph(top - 2.0f, m_Quest->location, Ui::CardText, Ui::Colors::Text);
        }
    }
    else if (m_Quest != nullptr)
    {
        // Not taken yet (the map only shows those); whether it can be taken now or waits for something first
        const bool available = QuestMap::CanBeTaken(
            *m_Quest, [](uint32_t hash) { return SavefileIO::IsProgressFlagSet(hash); }, SavefileIO::HasExpansionPass());
        std::string notYet = Localization::Get(Text::QuestNotYet);
#ifdef BOTW_COMPANION
        // Which quest it waits for, when that is what it waits for (0.2.14)
        const QuestMap::WaitedQuest waited = QuestMap::WaitsFor(*m_Quest, QuestMap::Entries());
        if (waited.quest != nullptr)
            notYet = Localization::Get(waited.until == QuestMap::Wait::Done    ? Text::QuestAfter
                                       : waited.until == QuestMap::Wait::Taken ? Text::QuestAfterTaking
                                                                               : Text::QuestDuring) + waited.quest->name;
#endif
        top = available ? Ui::StatusRow(top, Localization::Get(Text::QuestNotTaken), Ui::Colors::Warn, false)
                        : Ui::StatusRow(top, notYet, Ui::Colors::TextDim, false);
        if (!m_Quest->location.empty())
            top = Ui::Paragraph(top - 2.0f, m_Quest->location, Ui::CardText, Ui::Colors::Text);
        // Who to talk to, by the name the game gives them (0.2.5, quests.txt version 3)
        if (!m_Quest->giver.empty())
            top = Ui::Paragraph(top - 2.0f, Localization::Get(Text::QuestGivenBy) + m_Quest->giver, Ui::CardText,
                                Ui::Colors::Text);
    }
    else if (found && Map::IsManuallyMarked(m_Type, m_CompletionHash))
        top = Ui::StatusRow(top, Localization::Get(Text::MarkedByYou), Ui::Colors::Good);
    else if (isShrine)
    {
        top = found ? Ui::StatusRow(top, Localization::Get(Text::Discovered), Ui::Colors::Good)
                    : Ui::StatusRow(top, Localization::Get(Text::NotDiscovered), Ui::Colors::Warn, false);
        if (found)
        {
            top = SavefileIO::IsShrineCleared(m_CompletionHash)
                ? Ui::StatusRow(top, Localization::Get(Text::ShrineCompleted), Ui::Colors::Good)
                : Ui::StatusRow(top, Localization::Get(Text::NotCompleted), Ui::Colors::Warn, false);
            // How many chests the shrine has, from the flag of each one; the game's own flag tells when none is left.
            int opened = 0, total = 0;
            const bool counted = SavefileIO::GetShrineChests(m_CompletionHash, opened, total) && total > 0;
            const bool noneLeft = SavefileIO::HasAllShrineChests(m_CompletionHash) || (counted && opened == total);
            if (counted)
                top = Ui::StatusRow(top, Localization::Get(Text::Chests) + " " + std::to_string(noneLeft ? total : opened) +
                                             "/" + std::to_string(total),
                                    noneLeft ? Ui::Colors::Good : Ui::Colors::Warn, noneLeft);
            else
                top = noneLeft ? Ui::StatusRow(top, Localization::Get(Text::AllChestsOpened), Ui::Colors::Good)
                               : Ui::StatusRow(top, Localization::Get(Text::ChestsLeft), Ui::Colors::Warn, false);
        }
    }
    else if (m_Type == Data::ObjectType::GreatFairy)
    {
        // The spring of the horse god says so (it is not a fairy)
        static const uint32_t spring = ShrineFlags::Crc32("Location_MaronSpring");
        const bool horseGod = m_CompletionHash == spring;
        if (found)
            top = Ui::StatusRow(top, Localization::Get(horseGod ? Text::HorseGodAwake : Text::FairyAwake), Ui::Colors::Good);
        else if (horseGod)
            top = Ui::StatusRow(top, Localization::Get(Text::HorseGodAsleep), Ui::Colors::Warn, false);
    }
    else if (found)
    {
        // zayr39: the map only shows what is missing, so a card does not say that it is (asked by the user); only that
        // it was done meanwhile. The shrines and the quests above have more than one state to tell.
        // Not opened, but its item is had already (an armor-group chest): nothing left in it
        const bool had = m_Type == Data::ObjectType::SpecialChest && !SavefileIO::IsChestOpened(m_Chest->hash) &&
                         Data::GroupOf(m_Chest->contents) == Data::ChestGroup::Armor &&
                         SavefileIO::HasChestItem(m_Chest->item);
        const Text done = had                                           ? Text::ChestItemHad
                        : m_Chest != nullptr                            ? Text::Opened
                        : m_Type == Data::ObjectType::Tower             ? Text::TowerActivated
                        : m_Type == Data::ObjectType::Location          ? Text::Discovered
                        : m_Type == Data::ObjectType::BreakableWall     ? Text::Broken
                                                                        : Text::Defeated;
        top = Ui::StatusRow(top, Localization::Get(done), Ui::Colors::Good);
    }

    // zayr39: what to do to get to it, while it is missing. A chest that a flag makes says so only until it is there.
    const auto toDo = [&](Text text) { top = Ui::Note(top, Localization::Get(text)); };
    if (m_Chest != nullptr && !found)
    {
        const Data::ChestNote* note = Data::FindChestNote(m_Chest->hash);
        if (m_Chest->flags & Data::ChestEnemyCamp)
            toDo(Text::ChestEnemyCamp);
#ifdef COMPANION_LOG_CARDS
        else if (note != nullptr && (s_ForceNote || !(note->flag != 0 && SavefileIO::IsProgressFlagSet(note->flag))))
#else
        else if (note != nullptr && !(note->flag != 0 && SavefileIO::IsProgressFlagSet(note->flag)))
#endif
            toDo(static_cast<Text>(static_cast<int>(Text::ChestShrines) + static_cast<int>(note->how)));
    }
    else if (boss == Data::BossType::Stalnox && !found)
        toDo(Text::OnlyAtNight);
#ifdef BOTW_COMPANION
    // A shrine that is not there yet, or in ice: what brings it out, until it does (0.2.16)
    const Data::HiddenShrine* hidden = isShrine && !found ? Data::FindHiddenShrine(m_CompletionHash) : nullptr;
#ifdef COMPANION_LOG_CARDS
    const bool forceNote = s_ForceNote;
#else
    constexpr bool forceNote = false;
#endif
    if (hidden != nullptr && (forceNote || !(hidden->flag != 0 && SavefileIO::IsProgressFlagSet(hidden->flag))))
    {
        const std::string* quest = nullptr;
        for (const QuestMap::Entry& entry : QuestMap::Entries())
            if (hidden->quest != 0 && entry.startHash == hidden->quest)
                quest = &entry.name;
        if (quest != nullptr)
            top = Ui::Note(top, Localization::Get(Text::ShrineHiddenQuest) + *quest);
        else
            toDo(hidden->how == Data::HiddenHow::Ice             ? Text::ShrineIce
                 : hidden->how == Data::HiddenHow::Torches       ? Text::ShrineHiddenTorches
                 : hidden->how == Data::HiddenHow::LuminousStone ? Text::ShrineHiddenLuminous
                                                                 : Text::ShrineHiddenSomeQuest);
    }
    // The weapons hanging from a Hinox, as they are at the world's level now (0.2.14)
    const Data::HinoxNecklace* necklace = m_Type == Data::ObjectType::Hinox && !found
        ? Data::FindHinoxNecklace(m_CompletionHash) : nullptr;
    int weapons[Data::HinoxMostWeapons];
    for (int i = 0; i < Data::HinoxMostWeapons; ++i)
        weapons[i] = necklace != nullptr
            ? Data::HinoxWeaponAt(*necklace, i, SavefileIO::CurrentState.weaponLevel) : -1;
    SetWeapons(weapons);
    for (int i = 0; i < Data::HinoxMostWeapons; ++i)
        if (weapons[i] >= 0)
            top = Ui::PictureRow(m_WeaponPictures[i], top, Data::HinoxWeaponTable[weapons[i]].name);
#endif

    // What finishing a quest gives, where known for sure: side quests only (0.2.5, quests.txt version 3). Under the
    // quest log's text of a quest in progress, a little apart from it.
    if (m_Quest != nullptr && !m_Quest->reward.empty())
        top = Ui::Paragraph(top - (questStep >= 0 ? 8.0f : 2.0f), Localization::Get(Text::QuestReward) + m_Quest->reward,
                            Ui::CardText, Ui::Colors::Text);
    if (m_Quest != nullptr && questStep < 0 && !m_Quest->description.empty())
        top = Ui::Paragraph(top - 4.0f, m_Quest->description, Ui::CardSmall, Ui::Colors::TextDim);
    m_LastBottom = Ui::CardEnd(mark, top);

#ifndef BOTW_COMPANION
    // The BotW Companion shows no coordinates: the user follows the map (03/12)
    Ui::Coordinates(m_MapPosition);
#endif

    Ui::FlushShapes();
    if (m_Icon && m_Icon->m_Texture)
        m_Icon->Render();
    if (m_Picture && m_Picture->m_Texture)
        m_Picture->Render();
#ifdef BOTW_COMPANION
    for (TexturedQuad* picture : m_WeaponPictures)
        if (picture && picture->m_Texture)
            picture->Render();
#endif
}

bool ObjectInfo::IsPositionOn(const glm::vec2& position) const
{
    return position.x >= Ui::Left() && position.x <= Ui::Left() + Ui::PanelWidth &&
           position.y >= Ui::CardBottom(m_LastBottom) && position.y <= Ui::Top();
}

int ObjectInfo::QuestStep() const
{
    if (m_Quest == nullptr)
        return -1;
    return QuestMap::CurrentStep(*m_Quest, [](uint32_t hash) { return SavefileIO::IsProgressFlagSet(hash); });
}

glm::vec2 ObjectInfo::GetMapPosition() const
{
    return m_MapPosition;
}

ObjectInfo::~ObjectInfo()
{
    delete m_Icon;
    delete m_Picture;
#ifdef BOTW_COMPANION
    for (TexturedQuad* picture : m_WeaponPictures)
        delete picture;
#endif
}
