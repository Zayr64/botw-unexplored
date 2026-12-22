#include "SavefileIO.h"
#include "EnemyPlaces.h"
#include "HiddenShrines.h"
#include "HinoxWeapons.h"

#include <ctime>

#include <fstream>
#include <dirent.h>
#include <iostream>
#include <map>
#include <limits>
#include <stdio.h>

#include <switch.h>

#include "Accounts.h"
#include "Map.h"
#include "Dialog.h"
#include "GameMemory.h"
#include "LiveGameData.h"
#include "LocationState.h"
#include "Log.h"
#include "Progress.h"
#include "QuestMap.h"
#include "SaveLoadDecision.h"
#include "SaveParser.h"
#include "ShrineChests.h"
#include "ShrineFlags.h"
#ifdef BOTW_COMPANION
#include "LiveSave.h" // the Compendium's: the save of its tabs, made from the same scan
#include "SaveShare.h"
#endif

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <sstream>
#include <sys/stat.h>
#include <unordered_map>

namespace
{
    bool saveMounted = false;

    // `keep`: where to leave the file's bytes once parsed (the BotW Companion's tabs read them too).
    bool ParseFileIntoState(const char* filepath, SavefileIO::ParsedSaveState& parsedState,
                            std::vector<uint8_t>* keep = nullptr);

    // What the running game holds in memory.
    struct LiveState
    {
        SavefileIO::ParsedSaveState parsed;
        bool masterMode = false;
        std::string message; // why it could not be read
#ifdef BOTW_COMPANION
        bool tabsReady = false;        // the save of the Compendium's tabs was made from the same scan
        std::vector<uint8_t> tabsSave; // that save
        std::string tabsMessage;       // else why not (empty: `message`)
#endif
    };
    bool LoadLive(LiveState& live);

    // When a file was last written (POSIX time), 0 when unknown.
    uint32_t FileTime(const std::string& path)
    {
        struct stat info;
        if (stat(path.c_str(), &info) != 0 || info.st_mtime <= 0)
            return 0;
        return static_cast<uint32_t>(info.st_mtime);
    }

    bool ReadFileBuffer(const char* filepath, std::vector<uint8_t>& buffer)
    {
        if (!SavefileIO::FileExists(filepath))
            return false;

        std::ifstream file(filepath, std::ios::binary | std::ios::ate);
        const std::streamoff length = file.tellg();
        if (!file || length < 0 || length > static_cast<std::streamoff>(std::numeric_limits<uint32_t>::max()))
            return false;

        buffer.resize(static_cast<size_t>(length));
        file.seekg(0, std::ios::beg);
        return static_cast<bool>(file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size())));
    }

    void ApplyParsedState(SavefileIO::SaveState& state, const SavefileIO::ParsedSaveState& parsedState)
    {
        static_cast<SavefileIO::ParsedSaveState&>(state) = parsedState;
    }

    void CommitState(const SavefileIO::SaveState& candidate)
    {
        SavefileIO::CurrentState = candidate;
    }

    class SaveMountGuard
    {
    public:
        explicit SaveMountGuard(bool mounted) : m_Mounted(mounted) {}
        ~SaveMountGuard()
        {
            if (m_Mounted)
                SavefileIO::UnmountSavefile();
        }

    private:
        bool m_Mounted;
    };

    // The last look for a save found files of one, but none it could read.
    bool s_UnreadableSave = false;

    // Of the newest save of each mode in `dir` (its slot, -1 for none): whether Master Mode's was saved last, by the
    // rule of the slots of one mode (0.2.20: until then the app always opened Normal Mode's with the game closed).
    bool MasterModeSavedLast(const std::string& dir, int normalSlot, int masterSlot)
    {
        if (normalSlot == -1 || masterSlot == -1)
            return masterSlot != -1;
        std::vector<SaveLoadDecision::SlotCandidate> slots(2);
        slots[0].slot = normalSlot;
        slots[1].slot = masterSlot;
        for (SaveLoadDecision::SlotCandidate& slot : slots)
            slot.timestamp = SavefileIO::GetSavefileTimestamp(dir + std::to_string(slot.slot) + "/caption.sav");
        return SaveLoadDecision::PickMostRecentSlot(slots, [&dir](int slot) {
                   return SavefileIO::GetSavefilePlaytime(dir + std::to_string(slot) + "/game_data.sav");
               }) == masterSlot;
    }

    // The Hero's Path (defined further down).
    void LoadHeroPath(const std::string& folder);
    std::string ProfileFolder(u64 uid1, u64 uid2);
}

bool SavefileIO::LoadGamesave(bool loadMasterMode, bool chooseProfile, bool followGameMode)
{
    Log("Loading gamesave. Master mode: " + std::string(loadMasterMode ? "true" : "false") + 
       ", Choose profile (instead of automatic): " + std::string(chooseProfile ? "true" : "false"));

#ifdef BOTW_COMPANION
    // What the tabs read is shared again below, only when it is read now.
    SaveShare::Clear();
#endif
    SaveState candidate = CurrentState;
    const SaveLoadDecision::MountStatus mountStatus = MountSavefile(chooseProfile, candidate);

    Log("Mount status:", static_cast<int>(mountStatus));

    if (mountStatus == SaveLoadDecision::MountStatus::Success)
    {
        SaveMountGuard mountGuard(true);
        if (followGameMode) // the mode played last
            loadMasterMode = MasterModeSavedLast("save:/", candidate.mostRecentNormalModeFile, candidate.mostRecentMasterModeFile);
        const int saveSlot = loadMasterMode ? candidate.mostRecentMasterModeFile : candidate.mostRecentNormalModeFile;
        if (saveSlot == -1)
        {
            Log(loadMasterMode ? "No Master Mode savefile exists" : "No Normal Mode savefile exists");
            Map::m_NoSavefileDialog->Open(Dialog::Reason::NoSave);
            return false;
        }

        ParsedSaveState parsedState;
        std::vector<uint8_t> bytes;
        const std::string path = "save:/" + std::to_string(saveSlot) + "/game_data.sav";
        if (!ParseFileIntoState(path.c_str(), parsedState, &bytes))
        {
            Log(loadMasterMode ? "Master Mode savefile failed to parse" : "Normal Mode savefile failed to parse");
            Map::m_NoSavefileDialog->Open(Dialog::Reason::Damaged);
            return false;
        }

        ApplyParsedState(candidate, parsedState);
        candidate.loadedSavefile = true;
        candidate.gameIsRunning = false;
        candidate.noSavefileForUser = false;
        candidate.masterModeFileLoaded = loadMasterMode;
        candidate.liveSynced = false;
        candidate.liveMessage.clear();
        candidate.loadedSlot = saveSlot;
        candidate.saveTime = GetSavefileTimestamp("save:/" + std::to_string(saveSlot) + "/caption.sav");
        CommitState(candidate);
#ifdef BOTW_COMPANION
        // The Compendium's tabs read this same save.
        SaveShare::SetSave(std::move(bytes), saveSlot, candidate.saveTime,
                           SaveShare::ProfileName(candidate.accountUid1, candidate.accountUid2), loadMasterMode);
#endif
        Map::m_GameRunningDialog->SetOpen(false);
        Map::m_NoSavefileDialog->SetOpen(false);
        LoadHeroPath("save:/tracker/"); // the save is still mounted here

        if (!chooseProfile)
            CopySavefiles();
        return true;
    }
    // Failed to mount it. Can happen if no profile was choosen, or some other account thing went wrong 
    if (mountStatus == SaveLoadDecision::MountStatus::NotSelected) {
        Log("Profile picker closed without a selection");
        // With progress on the screen nothing changes; else it says what is missing (0.2.20: the map was empty)
        if (!CurrentState.loadedSavefile)
            Map::m_NoSavefileDialog->Open(Dialog::Reason::NoProfile);
        return false;
    }
    if (mountStatus == SaveLoadDecision::MountStatus::SaveInaccessible) {
        Log("Game is running. Reading its memory...");

        // The game's own flags are newer than any save. The backup stays as the fallback (and tells which
        // slots exist) when the memory cannot be read or the game runs the other mode.
        LiveState live;
        const bool liveRead = LoadLive(live);
#ifdef BOTW_COMPANION
        {
            // The tabs read what the game holds whatever its mode, as the BotW Compendium does; else a copy.
            const std::string profile = SaveShare::ProfileName(candidate.accountUid1, candidate.accountUid2);
            if (live.tabsReady)
                SaveShare::SetLive(std::move(live.tabsSave), profile, live.masterMode);
            else
                SaveShare::SetLiveFailed(live.tabsMessage.empty() ? live.message : live.tabsMessage, profile);
        }
#endif
        if (liveRead && followGameMode)
            loadMasterMode = live.masterMode;
        const bool useLive = liveRead && live.masterMode == loadMasterMode;

        Log("Loading backup...");
        std::vector<uint8_t> backup;
        const bool loadedBackupSuccess = LoadBackup(loadMasterMode, candidate, &backup, followGameMode && !liveRead);

        if (!loadedBackupSuccess && !useLive)
        {
            CurrentState.liveMessage = live.message; // shown by the dialog
            Map::m_GameRunningDialog->Open(Dialog::Reason::GameRunning);
            return false;
        }
        if (useLive)
        {
            ApplyParsedState(candidate, live.parsed);
            if (!loadedBackupSuccess)
            {
                candidate.loadedSlot = -1;
                candidate.saveTime = 0;
            }
        }
#ifdef BOTW_COMPANION
        if (!useLive)
            // What the map shows: the fairies of the header and the tabs come from it.
            SaveShare::SetCopy(std::move(backup), candidate.loadedSlot, candidate.saveTime);
#endif
        candidate.liveSynced = useLive;
        candidate.liveMessage = useLive ? std::string()
                              : liveRead ? std::string("the game is running the other mode") : live.message;
        Log(useLive ? std::string("Showing the progress read from the running game")
                    : "Showing the save backup: " + candidate.liveMessage);
        candidate.loadedSavefile = true;
        candidate.gameIsRunning = true;
        candidate.noSavefileForUser = false;
        candidate.masterModeFileLoaded = loadMasterMode;
        CommitState(candidate);
        // The game keeps the path in memory where this app does not read it: the copy of the last closed-game run.
        LoadHeroPath(ProfileFolder(candidate.accountUid1, candidate.accountUid2) + "/tracker/");
        Map::m_GameRunningDialog->SetOpen(false);
        Map::m_NoSavefileDialog->SetOpen(false);
        return true;
    }
    if (mountStatus == SaveLoadDecision::MountStatus::NoSave) {
        Log("The selected user has no save data");

        Map::m_NoSavefileDialog->Open(s_UnreadableSave ? Dialog::Reason::Damaged : Dialog::Reason::NoSave);

        return false;
    }

    Log("Unable to access account or profile picker");
    if (!CurrentState.loadedSavefile)
        Map::m_NoSavefileDialog->Open(Dialog::Reason::ProfileError);
    return false;
}

SaveLoadDecision::MountStatus SavefileIO::MountSavefile(bool openProfilePicker, SaveState& candidate)
{
    if (saveMounted)
    {
        Log("Refusing to mount an already mounted save");
        return SaveLoadDecision::MountStatus::AccountError;
    }
    s_UnreadableSave = false;

    Result rc = 0;
    const u64 botwId = 0x01007ef00011e000ULL;
    AccountUid uid = {candidate.accountUid1, candidate.accountUid2};

    if (!openProfilePicker)
    {
        if (accountUidIsValid(&uid))
        {
            Result rc = fsdevMountSaveDataReadOnly("save", botwId, uid);
            if (R_FAILED(rc))
            {
                Log("Failed to mount save (cached user)");
                candidate.gameIsRunning = true;
                return SaveLoadDecision::MountStatus::SaveInaccessible;
            }
            saveMounted = true;

            Log("Using cached account");

            candidate.mostRecentNormalModeFile = GetMostRecentSavefile("save:/", false);
            candidate.mostRecentMasterModeFile = GetMostRecentSavefile("save:/", true);
            candidate.masterModeFileExists = candidate.mostRecentMasterModeFile != -1;

            if (candidate.mostRecentNormalModeFile == -1 && candidate.mostRecentMasterModeFile == -1)
            {
                Log("No savefile exists (cached user)");
                UnmountSavefile();
                return SaveLoadDecision::MountStatus::NoSave;
            }

            return SaveLoadDecision::MountStatus::Success;
        } else {
            Log("No cached profile available");
        }
    }
    
    // Required for getting users
    rc = accountInitialize(AccountServiceType_Administrator);
    if (R_FAILED(rc)) {
        Log("accountInitialize() failed");
        return SaveLoadDecision::MountStatus::AccountError;
    }

    if (openProfilePicker)
    {
        const Accounts::ProfileSelection selection = Accounts::RequestProfileSelection();
        if (selection.status == Accounts::ProfileSelectionStatus::NotSelected)
        {
            accountExit();
            return SaveLoadDecision::MountStatus::NotSelected;
        }
        if (selection.status != Accounts::ProfileSelectionStatus::Selected)
        {
            accountExit();
            return SaveLoadDecision::MountStatus::AccountError;
        }
        uid = selection.uid;
    }
    else if (!accountUidIsValid(&uid))
    {
        rc = accountGetLastOpenedUser(&uid);
        bool couldGetUserAutomatically = false;

        if (R_SUCCEEDED(rc)) {
            // Check if there is a user that last opened an app (ex. if you have restarted the console)
            couldGetUserAutomatically = accountUidIsValid(&uid);
            if (!couldGetUserAutomatically) 
            {
                Log("No last user available.");
                
                // Try to get the user that was used to launch the app when holding down R
                rc = accountGetPreselectedUser(&uid);
                if (R_FAILED(rc))
                {
                    couldGetUserAutomatically = false;
                    Log("No user used to launch the app");
                } else if (accountUidIsValid(&uid))
                {
                    couldGetUserAutomatically = true;
                    Log("Got user used to launch the app");
                }
            } else {
                Log("Using last user used to launch app");
            }
        }

        if (!couldGetUserAutomatically) 
        {
            Log("Opening profile picker");
            const Accounts::ProfileSelection selection = Accounts::RequestProfileSelection();
            if (selection.status == Accounts::ProfileSelectionStatus::NotSelected)
            {
                accountExit();
                return SaveLoadDecision::MountStatus::NotSelected;
            }
            if (selection.status != Accounts::ProfileSelectionStatus::Selected)
            {
                accountExit();
                return SaveLoadDecision::MountStatus::AccountError;
            }
            uid = selection.uid;
        }
    }

    accountExit();

    if (!accountUidIsValid(&uid))
    {
        Log("No valid account uid was selected");
        return SaveLoadDecision::MountStatus::AccountError;
    } else {
        Log("Valid account uid from whatever profile selection method");
    }

    candidate.accountUid1 = uid.uid[0];
    candidate.accountUid2 = uid.uid[1];

    FsSaveDataInfoReader reader;
    FsSaveDataInfo info;
    s64 total_entries = 0;

    bool hasBotwSavedata = false;
    bool readerFailed = false;

    Result res = fsOpenSaveDataInfoReader(&reader, FsSaveDataSpaceId_User);
    if (R_FAILED(res)) {
        Log("fsOpenSaveDataInfoReader() failed");
        return SaveLoadDecision::MountStatus::AccountError;
    }

    while (true) {
        res = fsSaveDataInfoReaderRead(&reader, &info, 1, &total_entries);
        if (R_FAILED(res)) {
            readerFailed = true;
            break;
        }
        if (total_entries == 0) {
            break;
        }

        if (info.save_data_type == FsSaveDataType_Account) {
            // Check if the save is botw and belongs to the selected user
            if (info.application_id == botwId && info.uid.uid[0] == uid.uid[0] && info.uid.uid[1] == uid.uid[1])
            {
                hasBotwSavedata = true;
                Log("User has botw savedata");
                break;
            }
        }
    }

    fsSaveDataInfoReaderClose(&reader);

    if (readerFailed)
    {
        Log("fsSaveDataInfoReaderRead() failed");
        return SaveLoadDecision::MountStatus::AccountError;
    }

    if (!hasBotwSavedata)
    {
        Log("User has no botw save data");
        return SaveLoadDecision::MountStatus::NoSave;
    }

    rc = fsdevMountSaveDataReadOnly("save", botwId, uid);
    if (R_FAILED(rc))
    {
        Log("Botw is running. Failed to mount save (or fsdevMountSaveDataReadOnly() failed, who knows)");
        candidate.gameIsRunning = true;
        return SaveLoadDecision::MountStatus::SaveInaccessible;
    }
    saveMounted = true;

    candidate.mostRecentNormalModeFile = GetMostRecentSavefile("save:/", false);
    candidate.mostRecentMasterModeFile = GetMostRecentSavefile("save:/", true);
    candidate.masterModeFileExists = candidate.mostRecentMasterModeFile != -1;

    if (candidate.mostRecentNormalModeFile == -1 && candidate.mostRecentMasterModeFile == -1)
    {
        Log("No savefile exists, even though savedata exists");
        UnmountSavefile();
        return SaveLoadDecision::MountStatus::NoSave;
    }

    return SaveLoadDecision::MountStatus::Success;
}

bool SavefileIO::UnmountSavefile()
{
    if (!saveMounted)
        return true;

    if (R_FAILED(fsdevUnmountDevice("save")))
    {
        Log("Failed to unmount save");
        return false;
    }

    saveMounted = false;
    return true;
}

bool SavefileIO::LoadBackup(bool& masterMode, SaveState& candidate, std::vector<uint8_t>* keep, bool newest)
{
    std::string profileIdStr = std::to_string(candidate.accountUid1) + " - " + std::to_string(candidate.accountUid2);
    std::string savesFolder = "sdmc:/switch/botw-unexplored/saves/" + profileIdStr + "/";

    if (!DirectoryExists("sdmc:/switch/botw-unexplored"))
        return false;
    if (!DirectoryExists("sdmc:/switch/botw-unexplored/saves"))
        return false;
    if (!DirectoryExists(savesFolder))
    {
        Log("No backups exist for this user");
        return false;
    }

    // Get most recent savefile
    const int mostRecentNormalModeFile = GetMostRecentSavefile(savesFolder, false);
    const int mostRecentMasterModeFile = GetMostRecentSavefile(savesFolder, true);

    if (newest)
        masterMode = MasterModeSavedLast(savesFolder, mostRecentNormalModeFile, mostRecentMasterModeFile);

    const int saveSlot = masterMode ? mostRecentMasterModeFile : mostRecentNormalModeFile;
    if (saveSlot == -1)
        return false;
    std::string savefilePath = savesFolder + std::to_string(saveSlot) + "/game_data.sav";

    ParsedSaveState parsedState;
    if (!ParseFileIntoState(savefilePath.c_str(), parsedState, keep))
        return false;

    ApplyParsedState(candidate, parsedState);
    candidate.mostRecentNormalModeFile = mostRecentNormalModeFile;
    candidate.mostRecentMasterModeFile = mostRecentMasterModeFile;
    candidate.masterModeFileExists = mostRecentMasterModeFile != -1;
    candidate.loadedSlot = saveSlot;
    // Backups made before zayr8 have no caption.sav: then the time the backup was made.
    candidate.saveTime = GetSavefileTimestamp(savesFolder + std::to_string(saveSlot) + "/caption.sav");
    if (candidate.saveTime == 0)
        candidate.saveTime = FileTime(savefilePath);
    return true;
}

uint32_t SavefileIO::GetSavefilePlaytime(const std::string& filepath)
{
    std::vector<uint8_t> buffer;
    SaveParser::ParsedSaveState parsedState;
    if (!ReadFileBuffer(filepath.c_str(), buffer) || !SaveParser::ParseSaveBuffer(buffer.data(), buffer.size(), parsedState))
        return 0;
    return parsedState.playtime;
}

uint32_t SavefileIO::GetSavefileTimestamp(const std::string& captionPath)
{
    // Quietly: a copy from before zayr8 has no caption.sav. The file has 1,528 bytes; its first record is the time.
    FILE* file = fopen(captionPath.c_str(), "rb");
    if (file == nullptr)
        return 0;
    uint8_t bytes[4096];
    const size_t size = fread(bytes, 1, sizeof(bytes), file);
    fclose(file);
    return SaveParser::CaptionTime(bytes, size);
}

int SavefileIO::GetMostRecentSavefile(const std::string& dir, bool masterMode)
{
    // Normal Mode uses slots 0-5, Master Mode 6-7. The dates come from the caption.sav files (1.5 KB); a game_data.sav
    // (1 MB) is read only when the pick needs it, the newest first.
    const int first = masterMode ? 6 : 0;
    const int last = masterMode ? 7 : 5;
    const auto file = [&dir](int slot, const char* name) { return dir + std::to_string(slot) + "/" + name; };
    std::vector<SaveLoadDecision::SlotCandidate> slots;
    for (int i = first; i <= last; i++)
    {
        SaveLoadDecision::SlotCandidate slot;
        slot.slot = i;
        slot.timestamp = GetSavefileTimestamp(file(i, "caption.sav"));
        slots.push_back(slot);
    }
    SaveLoadDecision::SlotRule rule = SaveLoadDecision::SlotRule::None;
    const int mostRecent = SaveLoadDecision::PickMostRecentSlot(
        slots, [&file](int slot) { return GetSavefilePlaytime(file(slot, "game_data.sav")); }, &rule);
    // Each slot and the rule, so that a log tells why this one
    for (const SaveLoadDecision::SlotCandidate& slot : slots)
    {
        std::string line = "Slot " + std::to_string(slot.slot) + ": ";
        if (slot.timestamp != 0)
        {
            // The game writes its local time as if it were UTC (Map::SourceText)
            char saved[32] = "?";
            const time_t t = static_cast<time_t>(slot.timestamp);
            struct tm parts;
            if (gmtime_r(&t, &parts))
                strftime(saved, sizeof(saved), "%Y-%m-%d %H:%M:%S", &parts);
            line += std::string("saved ") + saved;
        }
        else if (access(file(slot.slot, "game_data.sav").c_str(), R_OK) == 0)
            line += "no date";
        else
            continue; // no save there
        if (slot.read)
            line += slot.playtime == 0 ? ", not a save"
                  : ", playtime " + std::to_string(slot.playtime / 3600) + " h " +
                        std::to_string(slot.playtime / 60 % 60) + " min";
        else if (slot.timestamp == 0)
            line += ", left out";
        Log(line);
    }
    for (const SaveLoadDecision::SlotCandidate& slot : slots) // a file of a save and none that can be read
        s_UnreadableSave = s_UnreadableSave ||
                           (mostRecent < 0 && access(file(slot.slot, "game_data.sav").c_str(), R_OK) == 0);
    if (mostRecent < 0)
        Log("No save in slots " + std::to_string(first) + " to " + std::to_string(last));
    else
        Log(std::string("Most recent save slot, by ") +
                (rule == SaveLoadDecision::SlotRule::ByDate ? "date:" : "playtime:"), mostRecent);
    return mostRecent;
}

namespace
{
    // A folder of the copies, made when missing: false (and the log says it) when it could not be.
    bool MakeFolder(const std::string& path)
    {
        if (SavefileIO::DirectoryExists(path) || mkdir(path.c_str(), 0777) == 0)
            return true;
        Log("Copy failed: could not make the folder " + path);
        return false;
    }
}

void SavefileIO::CopySavefiles()
{
    Log("Copying savefiles...");
    std::vector<std::string> savefileFolders;

    if (MostRecentNormalModeFile != -1)
        savefileFolders.push_back(std::to_string(MostRecentNormalModeFile));
    if (MostRecentMasterModeFile != -1)
        savefileFolders.push_back(std::to_string(MostRecentMasterModeFile));

    const std::string savesFolder = ProfileFolder(AccountUid1, AccountUid2);
    if (!MakeFolder("sdmc:/switch/botw-unexplored") || !MakeFolder("sdmc:/switch/botw-unexplored/saves") ||
        !MakeFolder(savesFolder))
        return;

    for (const std::string& slot : savefileFolders)
    {
        const std::string folder = savesFolder + "/" + slot;
        // game_data.sav first, its date (caption.sav) only once it is copied: a copy that did not finish never looks
        // newer than it is.
        std::string why;
        if (!MakeFolder(folder))
            continue;
        if (CopyFile("save:/" + slot + "/game_data.sav", folder + "/game_data.sav", why) &&
            CopyFile("save:/" + slot + "/caption.sav", folder + "/caption.sav", why))
            Log("Copied savefile " + slot + " to " + folder);
        else
            Log("Copy failed: " + why);
    }

    // The Hero's Path, kept with the copies for when the game is open.
    const std::string trackerFolder = savesFolder + "/tracker";
    if (!MakeFolder(trackerFolder))
        return;
    for (int i = 0; i < HeroPath::MaxFiles; ++i)
    {
        char name[32];
        std::snprintf(name, sizeof(name), "/trackblock%02d.sav", i);
        // Most of the 30 names are not there: asked quietly, not through FileExists, which logs each miss.
        const std::string source = std::string("save:/tracker") + name;
        std::string why;
        if (access(source.c_str(), R_OK) == 0 && !CopyFile(source, trackerFolder + name, why))
            Log("Copy failed: " + why);
    }
}

bool SavefileIO::CopyFile(const std::string& srcPath, const std::string& dstPath, std::string& why)
{
    // Written to "<name>.tmp" and given the name only once whole: a copy that stops halfway (the card full, the console
    // turned off) never takes the place of the last one. Horizon's file system does not rename over a file, so the old
    // copy is removed just before.
    const std::string tmpPath = dstPath + ".tmp";
    FILE* src = fopen(srcPath.c_str(), "rb");
    if (src == nullptr)
    {
        why = "could not open " + srcPath;
        return false;
    }
    FILE* dst = fopen(tmpPath.c_str(), "wb");
    if (dst == nullptr)
    {
        fclose(src);
        why = "could not write " + tmpPath;
        return false;
    }
    long expected = -1;
    if (fseek(src, 0, SEEK_END) == 0)
        expected = ftell(src);
    rewind(src);
    std::vector<char> buffer(0x50000);
    long copied = 0;
    bool written = true;
    size_t size;
    while (written && (size = fread(buffer.data(), 1, buffer.size(), src)) > 0)
    {
        written = fwrite(buffer.data(), 1, size, dst) == size;
        copied += static_cast<long>(size);
    }
    const bool readFailed = ferror(src) != 0;
    fclose(src);
    written = fflush(dst) == 0 && written;
    written = fclose(dst) == 0 && written;
    struct stat info;
    const long onCard = stat(tmpPath.c_str(), &info) == 0 ? static_cast<long>(info.st_size) : -1;
    if (readFailed)
        why = "could not read " + srcPath;
    else if (!written)
        why = "could not write " + tmpPath + " (card full?)";
    else if (copied != expected || onCard != expected)
        why = tmpPath + " has " + std::to_string(onCard) + " bytes of " + std::to_string(expected);
    else if (remove(dstPath.c_str()) != 0 && errno != ENOENT)
        why = "could not replace " + dstPath;
    if (!why.empty())
    {
        remove(tmpPath.c_str());
        return false;
    }
    if (rename(tmpPath.c_str(), dstPath.c_str()) != 0)
    {
        why = "could not rename " + tmpPath + " (the whole copy stays there)";
        return false;
    }
    return true;
}

bool SavefileIO::DirectoryExists(const std::string &filepath)
{
    DIR *dir = opendir(filepath.c_str());
    if (dir)
    {
        closedir(dir);

        return true;
    }
    else if (ENOENT == errno)
        return false;
    else
    {
        Log("DirectoryExists() error ", filepath);
        return false;
    }

    return false;
}

bool SavefileIO::FileExists(const std::string& filepath)
{
    int res = access(filepath.c_str(), R_OK);
    if (res < 0)
    {
        if (errno == ENOENT)
            Log("File doesn't exist (doesn't have to be bad)", filepath.c_str());
        else if (errno == EACCES)
            Log("File could not be read for some reason (doesn't have to be bad)", filepath.c_str());
        else
            Log("File access failed (doesn't have to be bad)", filepath.c_str());

        return false;
    }

    return true;
}

namespace
{
struct ShrineFlagTarget
{
    uint32_t locationHash;
    bool allChests;
};

// Clear_DungeonNNN and CompleteTreasure_DungeonNNN hashes, pointing back to the shrine's discovery hash.
const std::unordered_map<uint32_t, ShrineFlagTarget>& GetShrineFlagTable()
{
    static const std::unordered_map<uint32_t, ShrineFlagTarget> table = []()
    {
        std::unordered_map<uint32_t, ShrineFlagTarget> result;
        ShrineFlags::Hashes hashes;
        for (int i = 0; i < Data::ShrineCount; ++i)
            if (ShrineFlags::FromLocationHash(Data::Shrines[i].hash, hashes))
            {
                result[hashes.clear] = {Data::Shrines[i].hash, false};
                result[hashes.allChests] = {Data::Shrines[i].hash, true};
            }
        for (int i = 0; i < Data::DLCShrineCount; ++i)
            if (ShrineFlags::FromLocationHash(Data::DLCShrines[i].hash, hashes))
            {
                result[hashes.clear] = {Data::DLCShrines[i].hash, false};
                result[hashes.allChests] = {Data::DLCShrines[i].hash, true};
            }
        return result;
    }();
    return table;
}

// The flags of the chests inside the shrines, sorted.
const std::vector<uint32_t>& GetShrineChestFlags()
{
    static const std::vector<uint32_t> flags = []()
    {
        std::vector<uint32_t> result(Data::ShrineChestFlags, Data::ShrineChestFlags + Data::ShrineChestFlagsCount);
        std::sort(result.begin(), result.end());
        return result;
    }();
    return flags;
}

// Flags of the quest of the Champions' Ballad that are only set once it has begun. BalladOfHeroes_Ready is not
// one of them: it is set early in the game, long before the quest (and its shrines) can be reached.
const std::array<uint32_t, 3>& GetBalladStartedFlags()
{
    static const std::array<uint32_t, 3> flags = {{
        ShrineFlags::Crc32("BalladOfHeroes_Activated"),
        ShrineFlags::Crc32("BalladOfHeroes_Step01"),
        ShrineFlags::Crc32("BalladOfHeroes_Finish"),
    }};
    return flags;
}

// Every flag the map shows, by hash. A hash may belong to more than one list.
struct TrackedFlag
{
    Data::ObjectType type;
    void* object;
};

const std::unordered_multimap<uint32_t, TrackedFlag>& GetTrackedFlags()
{
    static const std::unordered_multimap<uint32_t, TrackedFlag> table = []()
    {
        std::unordered_multimap<uint32_t, TrackedFlag> result;
        for (int i = 0; i < Data::KoroksCount; ++i)
            result.insert({Data::Koroks[i].hash, {Data::ObjectType::Korok, &Data::Koroks[i]}});
        for (int i = 0; i < Data::ShrineCount; ++i)
            result.insert({Data::Shrines[i].hash, {Data::ObjectType::Shrine, &Data::Shrines[i]}});
        for (int i = 0; i < Data::DLCShrineCount; ++i)
            result.insert({Data::DLCShrines[i].hash, {Data::ObjectType::DLCShrine, &Data::DLCShrines[i]}});
        for (int i = 0; i < Data::LocationsCount; ++i)
            result.insert({Data::Locations[i].hash, {Data::ObjectType::Location, &Data::Locations[i]}});
        for (int i = 0; i < Data::HinoxesCount; ++i)
            result.insert({Data::Hinoxes[i].hash, {Data::ObjectType::Hinox, &Data::Hinoxes[i]}});
        for (int i = 0; i < Data::TalusesCount; ++i)
            result.insert({Data::Taluses[i].hash, {Data::ObjectType::Talus, &Data::Taluses[i]}});
        for (int i = 0; i < Data::MoldugasCount; ++i)
            result.insert({Data::Moldugas[i].hash, {Data::ObjectType::Molduga, &Data::Moldugas[i]}});
        for (int i = 0; i < Data::ChestsCount; ++i)
            result.insert({Data::Chests[i].hash, {Data::ObjectType::Chest, const_cast<Data::Chest*>(&Data::Chests[i])}});
        const auto addSpecial = [&](const Data::Chest* chests, int count)
        {
            for (int i = 0; i < count; ++i)
                result.insert({chests[i].hash, {Data::ObjectType::SpecialChest, const_cast<Data::Chest*>(&chests[i])}});
        };
        addSpecial(Data::ArmorChests, Data::ArmorChestsCount);
        addSpecial(Data::WeaponChests, Data::WeaponChestsCount);
        addSpecial(Data::MaterialChests, Data::MaterialChestsCount);
        for (int i = 0; i < Data::WallsCount; ++i)
            result.insert({Data::Walls[i].hash, {Data::ObjectType::BreakableWall, const_cast<Data::Wall*>(&Data::Walls[i])}});
        for (int i = 0; i < Data::LynelsCount; ++i)
            result.insert({Data::Lynels[i].hash, {Data::ObjectType::Lynel, const_cast<Data::Lynel*>(&Data::Lynels[i])}});
        return result;
    }();
    return table;
}

// Sorts the hash/value records (of a save file or of the running game) into the lists the map uses.
void ApplyRecords(const SaveParser::ParsedSaveState& bufferState, SavefileIO::ParsedSaveState& parsedState)
{
    const std::unordered_map<uint32_t, ShrineFlagTarget>& shrineFlags = GetShrineFlagTable();
    const std::unordered_multimap<uint32_t, TrackedFlag>& tracked = GetTrackedFlags();
    const std::vector<uint32_t>& shrineChestFlags = GetShrineChestFlags();
    const std::array<uint32_t, 3>& balladFlags = GetBalladStartedFlags();
    const std::vector<uint32_t>& progressFlags = Progress::TrackedFlags();
    const std::vector<uint32_t>& questFlags = QuestMap::Flags(); // the steps and markers of quests.txt too
    // and whether the items of the armor chests are had, what makes the special chests that come later, and what
    // makes or removes the Lynels that are not always there, and what brings out the hidden shrines; the enemies
    // defeated since the last Blood Moon and what makes or removes them
    static const std::vector<uint32_t> objectFlags = []()
    {
        std::vector<uint32_t> flags;
        for (int i = 0; i < Data::ChestItemOwnFlagsCount; ++i)
            flags.push_back(Data::ChestItemOwnFlags[i].hash);
        for (int i = 0; i < Data::ChestNotesCount; ++i)
            if (Data::ChestNotes[i].flag != 0)
                flags.push_back(Data::ChestNotes[i].flag);
        for (int i = 0; i < Data::LynelsCount; ++i)
            for (uint32_t flag : {Data::Lynels[i].from, Data::Lynels[i].until})
                if (flag != 0)
                    flags.push_back(flag);
        for (int i = 0; i < Data::HiddenShrinesCount; ++i)
            if (Data::HiddenShrines[i].flag != 0)
                flags.push_back(Data::HiddenShrines[i].flag);
        for (int i = 0; i < Data::EnemyPlacesCount; ++i)
            for (uint32_t flag : {Data::EnemyPlaces[i].hash, Data::EnemyPlaces[i].from, Data::EnemyPlaces[i].until})
                if (flag != 0)
                    flags.push_back(flag);
        std::sort(flags.begin(), flags.end());
        flags.erase(std::unique(flags.begin(), flags.end()), flags.end());
        return flags;
    }();
    // The kill counters that make the world's level, and where each is in the table
    static const std::unordered_map<uint32_t, int> killCounters = []()
    {
        std::unordered_map<uint32_t, int> result;
        for (int i = 0; i < Data::KillPointsCount; ++i)
            result[Data::KillPointsTable[i].flag] = i;
        return result;
    }();
    std::vector<int32_t> kills(Data::KillPointsCount, 0);
    for (const SaveParser::Record& record : bufferState.records)
    {
        const uint32_t hashValue = record.hash;
        // A value other than 0 means found, discovered, visited or defeated.
        const bool set = record.value != 0;
        BloodMoon::Take(hashValue, record.value, parsedState.bloodMoon);
        const auto counter = killCounters.find(hashValue);
        if (counter != killCounters.end())
            kills[counter->second] = static_cast<int32_t>(record.value);

        const auto shrineFlag = shrineFlags.find(hashValue);
        if (shrineFlag != shrineFlags.end() && set)
            (shrineFlag->second.allChests ? parsedState.allChestsShrines : parsedState.clearedShrines)
                .push_back(shrineFlag->second.locationHash);

        if (set)
        {
            if (std::binary_search(shrineChestFlags.begin(), shrineChestFlags.end(), hashValue))
                parsedState.openedShrineChests.push_back(hashValue);
            if (const LocationState::Entry* state = LocationState::ForFlag(hashValue))
                parsedState.doneLocationStates.push_back(state->locationHash);
            if (std::find(balladFlags.begin(), balladFlags.end(), hashValue) != balladFlags.end())
                parsedState.balladStarted = true;
            if (std::binary_search(progressFlags.begin(), progressFlags.end(), hashValue) ||
                std::binary_search(questFlags.begin(), questFlags.end(), hashValue) ||
                std::binary_search(objectFlags.begin(), objectFlags.end(), hashValue))
                parsedState.progressFlags.push_back(hashValue);
        }

        const auto range = tracked.equal_range(hashValue);
        for (auto it = range.first; it != range.second; ++it)
        {
            void* object = it->second.object;
            switch (it->second.type)
            {
            case Data::ObjectType::Korok:
                (set ? parsedState.foundKoroks : parsedState.missingKoroks).push_back(static_cast<Data::Korok*>(object));
                break;
            case Data::ObjectType::Shrine:
                (set ? parsedState.foundShrines : parsedState.missingShrines).push_back(static_cast<Data::Shrine*>(object));
                break;
            case Data::ObjectType::DLCShrine:
                (set ? parsedState.foundDLCShrines : parsedState.missingDLCShrines).push_back(static_cast<Data::DLCShrine*>(object));
                break;
            case Data::ObjectType::Location:
                (set ? parsedState.visitedLocations : parsedState.unexploredLocations).push_back(static_cast<Data::Location*>(object));
                break;
            case Data::ObjectType::Hinox:
                (set ? parsedState.defeatedHinoxes : parsedState.undefeatedHinoxes).push_back(static_cast<Data::Hinox*>(object));
                break;
            case Data::ObjectType::Talus:
                (set ? parsedState.defeatedTaluses : parsedState.undefeatedTaluses).push_back(static_cast<Data::Talus*>(object));
                break;
            case Data::ObjectType::Molduga:
                (set ? parsedState.defeatedMoldugas : parsedState.undefeatedMoldugas).push_back(static_cast<Data::Molduga*>(object));
                break;
            case Data::ObjectType::Chest:
            case Data::ObjectType::SpecialChest:
                if (set)
                {
                    parsedState.openedChests.push_back(hashValue);
                    // An opened chest of the Expansion Pass: this game has it.
                    if (static_cast<const Data::Chest*>(object)->flags & Data::ChestDlc)
                        parsedState.hasDlcChests = true;
                }
                break;
            case Data::ObjectType::BreakableWall:
                if (set)
                    parsedState.brokenWalls.push_back(hashValue);
                break;
            case Data::ObjectType::Lynel:
                if (set)
                    parsedState.defeatedLynels.push_back(hashValue);
                break;
            default:
                break;
            }
        }
    }

    std::sort(parsedState.openedChests.begin(), parsedState.openedChests.end());
    std::sort(parsedState.brokenWalls.begin(), parsedState.brokenWalls.end());
    std::sort(parsedState.defeatedLynels.begin(), parsedState.defeatedLynels.end());
    float points = 0.0f; // summed as the game does, in its order
    for (int i = 0; i < Data::KillPointsCount; ++i)
        if (kills[i] > 0)
            points += Data::KillPointsTable[i].points * static_cast<float>(kills[i]);
    parsedState.enemyLevel = points * Data::EnemyLevelPerPoint;
    parsedState.weaponLevel = points * Data::WeaponLevelPerPoint;
    std::sort(parsedState.progressFlags.begin(), parsedState.progressFlags.end());
    std::sort(parsedState.openedShrineChests.begin(), parsedState.openedShrineChests.end());
    std::sort(parsedState.doneLocationStates.begin(), parsedState.doneLocationStates.end());
    parsedState.hasDLC = bufferState.hasDLC;
    parsedState.hasDlcChests = parsedState.hasDlcChests || bufferState.hasDLC;
    parsedState.hasPlayerPosition = bufferState.hasPlayerPosition;
    parsedState.playerX = bufferState.playerPosition[0];
    parsedState.playerZ = bufferState.playerPosition[2];
    parsedState.playerPositionIsLive = false;
    parsedState.playerInsideShrine = false;
}

// The flags this app is about, every Korok, shrine and location: all there, or this is not the data it expects (the
// game's memory read wrong, or a save cut short: it lost the records of the highest hashes).
bool HasEveryTrackedFlag(const SavefileIO::ParsedSaveState& parsed)
{
    return parsed.foundKoroks.size() + parsed.missingKoroks.size() >= static_cast<size_t>(Data::KoroksCount) &&
           parsed.foundShrines.size() + parsed.missingShrines.size() >= static_cast<size_t>(Data::ShrineCount) &&
           parsed.visitedLocations.size() + parsed.unexploredLocations.size() >= static_cast<size_t>(Data::LocationsCount);
}

    HeroPath::Path s_HeroPath;
    double s_HeroPathMeters = 0.0;

    std::string ProfileFolder(u64 uid1, u64 uid2)
    {
        return "sdmc:/switch/botw-unexplored/saves/" + std::to_string(uid1) + " - " + std::to_string(uid2);
    }

    // The trackblock files of `folder` ("save:/tracker/" or the copy on the SD) made into the Hero's Path.
    void LoadHeroPath(const std::string& folder)
    {
        std::vector<HeroPath::Record> records;
        int files = 0;
        for (int i = 0; i < HeroPath::MaxFiles; ++i)
        {
            char name[32];
            std::snprintf(name, sizeof(name), "trackblock%02d.sav", i);
            // Most of the 30 names are not there: asked quietly first, as in the copy, not through FileExists.
            const std::string path = folder + name;
            if (access(path.c_str(), R_OK) != 0)
                continue;
            std::vector<uint8_t> data;
            if (!ReadFileBuffer(path.c_str(), data))
                continue;
            std::string error;
            if (!HeroPath::ReadFile(data.data(), data.size(), records, error))
            {
                Log("HERO PATH: " + std::string(name) + ": " + error);
                continue;
            }
            ++files;
        }
        s_HeroPath = HeroPath::Build(std::move(records));
        s_HeroPathMeters = HeroPath::Length(s_HeroPath);
        Log("HERO PATH: " + folder + ", " + std::to_string(files) + " files, " + std::to_string(s_HeroPath.points) +
            " points in " + std::to_string(s_HeroPath.segments.size()) + " segments, " +
            std::to_string(static_cast<int>(s_HeroPathMeters / 1000.0)) + " km");
    }

bool ParseFileIntoState(const char *filepath, SavefileIO::ParsedSaveState& parsedState, std::vector<uint8_t>* keep)
{
    Log("Opening savefile", filepath);

    std::vector<uint8_t> buffer;
    SaveParser::ParsedSaveState bufferState;
    if (!ReadFileBuffer(filepath, buffer) || !SaveParser::ParseSaveBuffer(buffer.data(), buffer.size(), bufferState))
        return false;

    ApplyRecords(bufferState, parsedState);
    if (!HasEveryTrackedFlag(parsedState))
    {
        Log("Not a whole save (cut short?): Koroks, shrines or locations missing in", filepath);
        return false;
    }
    Log("User has DLC:", parsedState.hasDLC ? "true" : "false");

    Log("Successfully parsed file", filepath);
    if (keep)
        keep->swap(buffer);

    return true;
}

// AoC_HardMode_Enabled: set by the game while it runs in Master Mode (not stored in the save).
constexpr uint32_t HardModeEnabledHash = 0xE51256E2;
// Text flags that say which map the game is on: its type ("MainField", "CDungeon"...) and its name
// ("E-6" for a piece of the world, "Dungeon042" for a shrine). The game writes them with every save.
constexpr uint32_t MapTypeHash = 0xD913B769;
constexpr uint32_t MapNameHash = 0x0BEE9E46;

class LiveCollector : public LiveGameData::Visitor
{
public:
    SaveParser::ParsedSaveState state;
    bool hardMode = false;
    char mapType[33] = {};
    char mapName[33] = {};
    bool hasSavePosition = false;
    float savePosition[3] = {};

    void OnFlag(LiveGameData::FlagKind kind, uint32_t hash, const uint8_t* value, uint64_t) override
    {
        switch (kind)
        {
        case LiveGameData::FlagKind::Bool:
        {
            const bool set = (value[0] & 1) != 0;
            SaveParser::Record record;
            record.hash = hash;
            record.value = set ? 1u : 0u;
            state.records.push_back(record);
            if (hash == SaveParser::BalladOfHeroesReadyHash && set)
                state.hasDLC = true;
            else if (hash == HardModeEnabledHash && set)
                hardMode = true;
            break;
        }
        case LiveGameData::FlagKind::S32:
        {
            SaveParser::Record record;
            record.hash = hash;
            std::memcpy(&record.value, value, sizeof(record.value));
            state.records.push_back(record);
            if (hash == SaveParser::PlaytimeHash && record.value > state.playtime)
                state.playtime = record.value;
            break;
        }
        case LiveGameData::FlagKind::F32:
        {
            // As the save keeps them: the bits of the float (the world's clock, the Blood Moon timer).
            SaveParser::Record record;
            record.hash = hash;
            std::memcpy(&record.value, value, sizeof(record.value));
            state.records.push_back(record);
            break;
        }
        case LiveGameData::FlagKind::String32:
            if (hash == MapTypeHash)
                std::memcpy(mapType, value, 32);
            else if (hash == MapNameHash)
                std::memcpy(mapName, value, 32);
            break;
        case LiveGameData::FlagKind::Vector3f:
            if (hash == SaveParser::PlayerSavePosHash)
            {
                std::memcpy(savePosition, value, sizeof(savePosition));
                hasSavePosition = true;
            }
            break;
        default:
            break;
        }
    }
};

#ifdef BOTW_COMPANION
// The BotW Companion: one scan of the game's memory gives the map its flags and the Compendium's tabs their save.
class BothVisitors : public LiveGameData::Visitor
{
public:
    BothVisitors(LiveGameData::Visitor& map, LiveGameData::Visitor& tabs) : m_Map(map), m_Tabs(tabs) {}

    void OnFlag(LiveGameData::FlagKind kind, uint32_t hash, const uint8_t* value, uint64_t address) override
    {
        m_Map.OnFlag(kind, hash, value, address);
        m_Tabs.OnFlag(kind, hash, value, address);
    }

    void OnArrayElement(LiveGameData::FlagKind kind, uint32_t hash, int index, const uint8_t* value) override
    {
        m_Map.OnArrayElement(kind, hash, index, value);
        m_Tabs.OnArrayElement(kind, hash, index, value);
    }

private:
    LiveGameData::Visitor& m_Map;
    LiveGameData::Visitor& m_Tabs;
};

// The tabs' save from the scan, with the BotW Compendium's own checks (compendium/app/SaveSource.cpp).
void MakeTabsSave(bool scanned, const LiveGameData::Report& report, const Compendium::LiveSave& tabs, LiveState& live)
{
    std::string why;
    if (!scanned)
        why = report.error;
    else if (!report.f32)
        why = "the game's stamina could not be read";
    else if (report.arraysFound != Compendium::LiveArrayCount())
        why = "the game's pouch could not be read";
    else if (!tabs.Build(live.tabsSave, why))
        live.tabsSave.clear();
    live.tabsReady = why.empty();
    live.tabsMessage = why;
    if (live.tabsReady)
        Log("LIVE: the tabs' save made from the same scan, records", static_cast<int>(tabs.RecordCount()));
    else
        Log("LIVE: no save for the tabs:", why);
}
#endif

// World position of the shrine whose map is "DungeonNNN".
bool ShrinePosition(const char* mapName, float& x, float& z)
{
    int number = -1;
    if (std::sscanf(mapName, "Dungeon%3d", &number) != 1 || number < 0)
        return false;
    char flagName[40];
    std::snprintf(flagName, sizeof(flagName), "Location_Dungeon%03d", number);
    const uint32_t hash = ShrineFlags::Crc32(flagName);
    if (const Data::Shrine* shrine = Data::ShrineExists(hash))
    {
        x = shrine->x;
        z = shrine->y;
        return true;
    }
    if (const Data::DLCShrine* shrine = Data::DLCShrineExists(hash))
    {
        x = shrine->x;
        z = shrine->y;
        return true;
    }
    return false;
}

bool LoadLive(LiveState& live)
{
    const GameMemory::Status status = GameMemory::Open(live.message);
    if (status != GameMemory::Status::Ready)
    {
        Log("LIVE: not available:", live.message);
        return false;
    }

    const LiveGameData::Layout& layout = LiveGameData::Botw160();
    LiveCollector collector;
    collector.state.records.reserve(70000);
    LiveGameData::Report report;
    LiveGameData::Options options;
    options.f32 = true; // the world's clock and the Blood Moon timer; never makes the scan fail
#ifdef BOTW_COMPANION
    // The same scan makes the save of the Compendium's tabs: the pouch's arrays come along (the map skips them).
    Compendium::LiveSave tabs;
    BothVisitors both(collector, tabs);
    options.arrays = Compendium::LiveArrays();
    options.arrayCount = Compendium::LiveArrayCount();
    LiveGameData::Visitor& visitor = both;
#else
    LiveGameData::Visitor& visitor = collector;
#endif
    const bool scanned = LiveGameData::Scan(GameMemory::Reader(), GameMemory::MainBase(), layout, visitor, report, options);
    std::istringstream details(report.details);
    for (std::string line; std::getline(details, line);)
        Log("LIVE: " + line);
#ifdef BOTW_COMPANION
    MakeTabsSave(scanned, report, tabs, live);
#endif
    if (!scanned)
    {
        GameMemory::Close();
        live.message = report.error;
        return false;
    }

    float position[3] = {0.0f, 0.0f, 0.0f};
    const bool hasLivePosition = LiveGameData::ReadPlayerPosition(GameMemory::Reader(), GameMemory::MainBase(), layout, position) &&
                                 SaveParser::IsPlausiblePosition(position);
    GameMemory::Close();

    if (collector.state.playtime == 0)
    {
        Log("LIVE: no playtime, the game is still at the title screen");
        live.message = "the game has not loaded a save yet";
        return false;
    }

    ApplyRecords(collector.state, live.parsed);
    const size_t koroks = live.parsed.foundKoroks.size() + live.parsed.missingKoroks.size();
    const size_t shrines = live.parsed.foundShrines.size() + live.parsed.missingShrines.size();
    const size_t locations = live.parsed.visitedLocations.size() + live.parsed.unexploredLocations.size();
    Log("LIVE: records " + std::to_string(collector.state.records.size()) + ", koroks " + std::to_string(koroks) +
        ", shrines " + std::to_string(shrines) + ", locations " + std::to_string(locations) + ", playtime " +
        std::to_string(collector.state.playtime) + ", map " + collector.mapType + " " + collector.mapName);
    if (!HasEveryTrackedFlag(live.parsed))
    {
        live.message = "the game's flags do not match this app";
        return false;
    }

    live.masterMode = collector.hardMode;
    live.parsed.hasPlayerPosition = false;
    const bool onWorldMap = collector.mapType[0] == '\0' || std::strcmp(collector.mapType, "MainField") == 0;
    if (!onWorldMap)
    {
        // Inside a shrine (or another map of its own) Link's coordinates are not those of the world map.
        if (ShrinePosition(collector.mapName, live.parsed.playerX, live.parsed.playerZ))
        {
            live.parsed.hasPlayerPosition = true;
            live.parsed.playerPositionIsLive = true;
            live.parsed.playerInsideShrine = true;
        }
    }
    else if (hasLivePosition)
    {
        live.parsed.hasPlayerPosition = true;
        live.parsed.playerPositionIsLive = true;
        live.parsed.playerX = position[0];
        live.parsed.playerZ = position[2];
    }
    else if (collector.hasSavePosition && SaveParser::IsPlausiblePosition(collector.savePosition))
    {
        live.parsed.hasPlayerPosition = true;
        live.parsed.playerX = collector.savePosition[0];
        live.parsed.playerZ = collector.savePosition[2];
    }
    return true;
}
}

const HeroPath::Path& SavefileIO::GetHeroPath()
{
    return s_HeroPath;
}

double SavefileIO::HeroPathMeters()
{
    return s_HeroPathMeters;
}

bool SavefileIO::ParseFile(const char *filepath)
{
    ParsedSaveState parsedState;
    if (!ParseFileIntoState(filepath, parsedState))
        return false;

    SaveState candidate = CurrentState;
    ApplyParsedState(candidate, parsedState);
    candidate.loadedSavefile = true;
    CommitState(candidate);
    return true;
}

SavefileIO::SaveState SavefileIO::CurrentState;
std::vector<Data::Korok *>& SavefileIO::foundKoroks = CurrentState.foundKoroks;
std::vector<Data::Korok *>& SavefileIO::missingKoroks = CurrentState.missingKoroks;
std::vector<Data::Shrine*>& SavefileIO::foundShrines = CurrentState.foundShrines;
std::vector<Data::Shrine*>& SavefileIO::missingShrines = CurrentState.missingShrines;
std::vector<Data::DLCShrine*>& SavefileIO::foundDLCShrines = CurrentState.foundDLCShrines;
std::vector<Data::DLCShrine*>& SavefileIO::missingDLCShrines = CurrentState.missingDLCShrines;
std::vector<Data::Location *>& SavefileIO::visitedLocations = CurrentState.visitedLocations;
std::vector<Data::Location *>& SavefileIO::unexploredLocations = CurrentState.unexploredLocations;
std::vector<Data::Hinox *>& SavefileIO::defeatedHinoxes = CurrentState.defeatedHinoxes;
std::vector<Data::Hinox *>& SavefileIO::undefeatedHinoxes = CurrentState.undefeatedHinoxes;
std::vector<Data::Talus *>& SavefileIO::defeatedTaluses = CurrentState.defeatedTaluses;
std::vector<Data::Talus *>& SavefileIO::undefeatedTaluses = CurrentState.undefeatedTaluses;
std::vector<Data::Molduga *>& SavefileIO::defeatedMoldugas = CurrentState.defeatedMoldugas;
std::vector<Data::Molduga *>& SavefileIO::undefeatedMoldugas = CurrentState.undefeatedMoldugas;
u64& SavefileIO::AccountUid1 = CurrentState.accountUid1;
u64& SavefileIO::AccountUid2 = CurrentState.accountUid2;
int& SavefileIO::MostRecentNormalModeFile = CurrentState.mostRecentNormalModeFile;
int& SavefileIO::MostRecentMasterModeFile = CurrentState.mostRecentMasterModeFile;
bool& SavefileIO::LoadedSavefile = CurrentState.loadedSavefile;
bool& SavefileIO::GameIsRunning = CurrentState.gameIsRunning;
bool& SavefileIO::LiveSynced = CurrentState.liveSynced;
bool& SavefileIO::NoSavefileForUser = CurrentState.noSavefileForUser;
bool& SavefileIO::MasterModeFileExists = CurrentState.masterModeFileExists;
bool& SavefileIO::MasterModeFileLoaded = CurrentState.masterModeFileLoaded;
bool& SavefileIO::HasDLC = CurrentState.hasDLC;
int& SavefileIO::MasterModeSlot = CurrentState.masterModeSlot;

bool SavefileIO::IsShrineCleared(uint32_t locationHash)
{
    const std::vector<uint32_t>& cleared = CurrentState.clearedShrines;
    return std::find(cleared.begin(), cleared.end(), locationHash) != cleared.end();
}

bool SavefileIO::IsLynelDefeated(uint32_t flagHash)
{
    return std::binary_search(CurrentState.defeatedLynels.begin(), CurrentState.defeatedLynels.end(), flagHash);
}

bool SavefileIO::IsChestOpened(uint32_t flagHash)
{
    return std::binary_search(CurrentState.openedChests.begin(), CurrentState.openedChests.end(), flagHash);
}

bool SavefileIO::IsWallBroken(uint32_t flagHash)
{
    return std::binary_search(CurrentState.brokenWalls.begin(), CurrentState.brokenWalls.end(), flagHash);
}

bool SavefileIO::GetShrineChests(uint32_t locationHash, int& opened, int& total)
{
    const Data::ShrineChestList* list = ShrineChests::Find(locationHash);
    if (list == nullptr)
        return false;
    total = list->count;
    opened = ShrineChests::CountOpened(*list, CurrentState.openedShrineChests.data(),
                                       static_cast<int>(CurrentState.openedShrineChests.size()));
    return true;
}

bool SavefileIO::IsLocationStateDone(uint32_t locationHash)
{
    return std::binary_search(CurrentState.doneLocationStates.begin(), CurrentState.doneLocationStates.end(), locationHash);
}

bool SavefileIO::DlcShrinesAppear()
{
    // One of them already found also tells that the quest has begun.
    return CurrentState.balladStarted || !CurrentState.foundDLCShrines.empty();
}

bool SavefileIO::IsProgressFlagSet(uint32_t flagHash)
{
    return std::binary_search(CurrentState.progressFlags.begin(), CurrentState.progressFlags.end(), flagHash);
}

bool SavefileIO::HasChestItem(uint16_t item)
{
    for (int i = 0; i < Data::ChestItemOwnFlagsCount; ++i)
        if (Data::ChestItemOwnFlags[i].item == item && IsProgressFlagSet(Data::ChestItemOwnFlags[i].hash))
            return true;
    return false;
}

bool SavefileIO::HasExpansionPass()
{
    return CurrentState.hasDlcChests || CurrentState.masterModeFileExists;
}

bool SavefileIO::HasAllShrineChests(uint32_t locationHash)
{
    const std::vector<uint32_t>& chests = CurrentState.allChestsShrines;
    return std::find(chests.begin(), chests.end(), locationHash) != chests.end();
}
