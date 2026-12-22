#include "Localization.h"

#include <array>

namespace
{
    const std::string english[] = {
        "Exit", // Exit
        "Choose profile", // ChooseProfile
        "Try again", // TryAgain
        "No save found", // NoSaveTitle
        "This profile has no Breath of the Wild save.", // NoSaveText
        "The save could not be read", // DamagedSaveTitle
        "The newest save of this profile is damaged or incomplete.", // DamagedSaveText
        "No profile chosen", // NoProfileTitle
        "Choose the profile that plays Breath of the Wild.", // NoProfileText
        "The profiles could not be read", // ProfileErrorTitle
        "The console did not answer.", // ProfileErrorText
        "The game could not be read", // GameRunningTitle
        "Open this app once with the game closed.\nIt keeps a copy of the save to show while you play.", // GameRunningText
        "No", // No
        "Legend", // Legend
        "B - close", // Close
        "Koroks", // Koroks
        "Shrines", // Shrines
        "Hinoxes", // Hinoxes
        "Taluses", // Taluses
        "Moldugas", // Moldugas
        "Locations", // Locations
        "Y - mark as found", // MarkFound
        "Position", // Position
        "Found", // Found
        "Object info", // ObjectInfo
        "Nearest missing", // NextMissing
        "Korok", // Korok
        "Shrine", // Shrine
        "DLC Shrine", // DLCShrine
        "Location", // Location
        "Hinox", // Hinox
        "Talus", // StoneTalus
        "Molduga", // Molduga
        "Map", // MapCompletion
        "Completed", // ShrineCompleted
        "Open", // HintOpen
        "Nearest", // HintNearest
        "At aim", // HintAtAim
        "Link", // HintLink
        "Legend", // HintLegend
        "Sync", // HintSync
        "Exit", // HintExit
        "Back", // HintBack
        "Photo", // HintPhoto
        "Mark found", // HintMarkFound
        "Previous / next", // HintPreviousNext
        "Others here", // HintOthersHere
        "Show / hide", // HintShowHide
        "Close", // HintClose
        "Master mode", // HintMasterMode
        "Normal mode", // HintNormalMode
        "Map completion", // MapCompletionLong
        "Discovered", // Discovered
        "Not discovered", // NotDiscovered
        "Not completed", // NotCompleted
        "All chests opened", // AllChestsOpened
        "Chests left", // ChestsLeft
        "Marked as found by you", // MarkedByYou
        "Defeated", // Defeated
        "Korok seed", // KorokSeed
        "Marked as found", // ToastMarked
        "Synced with the game", // ToastSynced
        "Synced with the game: nothing new", // ToastNoChange
        "Could not read the game", // ToastSyncFailed
        "Nothing under the aim", // ToastNothingHere
        "Nothing missing in the categories shown", // ToastNothingMissing
        "new", // NewSince
        "of", // Of
        "Chests", // Chests
        "Armor & key items", // ArmorChests
        "Rare weapons", // WeaponChests
        "Rare materials", // MaterialChests
        "Rare chests", // RareChests
        "Treasure chest", // TreasureChest
        "Special chest", // SpecialChest
        "Opened", // Opened
        "Defeat the whole camp", // ChestEnemyCamp
        "Complete all 120 shrines", // ChestShrines
        "Defeat Master Kohga", // ChestKohga
        "After Vah Ruta, talk to Dorephan", // ChestRuta
        "After Vah Rudania, talk to Bludo", // ChestRudania
        "After Vah Medoh, talk to Kaneli", // ChestMedoh
        "After Vah Naboris, talk to Riju", // ChestNaboris
        "Quest: Xenoblade Chronicles 2", // ChestCollaboration
        "Defeat the Stalnox here", // ChestStalnox
        "Break the cracked wall", // ChestWall
        "Buried: use Magnesis", // ChestMagnesis
        "Red", // RedHinox
        "Blue", // BlueHinox
        "Black", // BlackHinox
        "Stalnox", // Stalnox
        "Stalnox", // StalnoxAllDay
        "Stone", // StoneTalusType
        "Luminous", // LuminousTalus
        "Rare", // RareTalus
        "Igneo", // IgneoTalus
        "Frost", // FrostTalus
        "Only at night", // OnlyAtNight
        "Only in Master Mode", // OnlyInMasterMode
        "Enemy camps", // EnemyCamps
        "Enemy camp", // EnemyCamp
        "Lynels", // Lynels
        "Lynel", // Lynel
        "Red-Maned", // RedLynel
        "Blue-Maned", // BlueLynel
        "White-Maned", // WhiteLynel
        "Silver", // SilverLynel
        "Golden", // GoldLynel
        "Breakable walls", // Walls
        "Breakable wall", // BreakableWall
        "Broken", // Broken
        "Towers", // Towers
        "Chests in shrines", // ShrineChests
        "Great Fairies", // GreatFairies
        "Divine Beasts", // DivineBeasts
        "Chests in Divine Beasts", // DivineBeastChests
        "Hyrule Compendium", // Compendium
        "Creatures", // Creatures
        "Monsters", // Monsters
        "Materials", // Materials
        "Equipment", // Equipment
        "Treasure", // Treasure
        "Memories", // Memories
        "quests", // QuestsToTake
        "Blood Moon", // BloodMoon
        "Hero's Path", // HeroPath
        "Quests", // Quests
        "Quests in progress", // QuestsInProgressLabel
        "Quests to take", // QuestsToTakeLabel
        "Quest", // Quest
        "Side quest", // SideQuestTitle
        "Shrine quest", // ShrineQuestTitle
        "Not taken yet", // QuestNotTaken
        "Not available yet: something else first", // QuestNotYet
        "After: ", // QuestAfter
        "After taking: ", // QuestAfterTaking
        "During: ", // QuestDuring
        "Hidden. Quest: ", // ShrineHiddenQuest (its name follows)
        "Hidden until a quest", // ShrineHiddenSomeQuest (without quests.txt)
        "Hidden: light the torches nearby", // ShrineHiddenTorches
        "Hidden: leave a Luminous Stone nearby", // ShrineHiddenLuminous
        "Frozen in ice: melt it", // ShrineIce
        "Main quest", // MainQuestTitle
        "In progress", // QuestInProgress
        "No marker in the game for this step: where the quest was taken", // QuestNoMarker
        "Given by ", // QuestGivenBy (a name follows)
        "Reward: ", // QuestReward (what it is follows)
        "Tower", // Tower
        "Great Fairy Fountain", // GreatFairy
        "Activated", // TowerActivated
        "The fairy is awake", // FairyAwake
        "You already have it: not opened", // ChestItemHad
        "The horse god is awake", // HorseGodAwake
        "The horse god sleeps", // HorseGodAsleep
        "Section", // HintSection
        "Hero's Path on", // HeroPathOn
        "Hero's Path off", // HeroPathOff
        "No Hero's Path to show", // HeroPathNone
        "Next nearest", // HintNext
        "Next area", // HintNextArea
        "Source", // HintSource
        "Whole map", // HintFullMap
        "Next place", // HintNextPlace
        "Type", // HintType
        "Nearest missing", // HintNearestMissing
        "Move", // HintMove
        "Reset zoom", // HintResetZoom
    };

    static_assert(sizeof(english) / sizeof(english[0]) == static_cast<size_t>(Localization::Text::Count), "English strings are incomplete");
}

const std::string& Localization::Get(Text text)
{
    return english[static_cast<unsigned int>(text)];
}

const std::string& Localization::GetObjectTypeName(Data::ObjectType objectType)
{
    const std::array<Text, static_cast<size_t>(Data::ObjectType::Count)> names = {{
        Text::Korok, Text::Shrine, Text::DLCShrine, Text::Location,
        Text::Hinox, Text::StoneTalus, Text::Molduga, Text::TreasureChest, Text::SpecialChest,
        Text::BreakableWall, Text::Quest, Text::Tower, Text::GreatFairy, Text::EnemyCamp, Text::Lynel
    }};
    static_assert(names.size() == static_cast<size_t>(Data::ObjectType::Count), "Singular names must match ObjectType");
    const int index = static_cast<int>(objectType);
    if (index < 0 || index >= static_cast<int>(names.size()))
        return Get(Text::ObjectInfo);
    return Get(names[static_cast<size_t>(index)]);
}
