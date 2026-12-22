#include "SaveSource.h"

#include <cstdio>
#include <cstring>
#include <sstream>
#include <sys/stat.h>

#include <switch.h>

#include "GameMemory.h"
#include "LiveGameData.h"
#include "LiveSave.h"
#include "Log.h"
#include "SaveLoadDecision.h"
#include "SaveParser.h"
#ifdef BOTW_COMPANION
#include "SaveShare.h"
#endif

namespace SaveSource
{
    namespace
    {
        const u64 BotwId = 0x01007ef00011e000ULL;
        const char* AppFolder = "sdmc:/switch/botw-compendium";
        const char* CopyFolder = "sdmc:/switch/botw-compendium/save";
#ifdef BOTW_COMPANION
        constexpr int LastSlot = 7; // Master Mode's are 6 and 7
#else
        constexpr int LastSlot = 5;
#endif

        bool ReadFile(const std::string& path, std::vector<uint8_t>& out)
        {
            FILE* f = fopen(path.c_str(), "rb");
            if (!f)
                return false;
            out.clear();
            uint8_t buffer[16384];
            size_t n;
            while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0)
                out.insert(out.end(), buffer, buffer + n);
            fclose(f);
            return !out.empty();
        }

        bool WriteFile(const std::string& path, const std::vector<uint8_t>& bytes)
        {
            FILE* f = fopen(path.c_str(), "wb");
            if (!f)
                return false;
            const bool ok = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
            return fclose(f) == 0 && ok;
        }

        uint32_t CaptionTime(const std::string& path)
        {
            std::vector<uint8_t> caption;
            return ReadFile(path, caption) ? SaveParser::CaptionTime(caption.data(), caption.size()) : 0;
        }

        // The newest save among `folders` (each with a game_data.sav and its caption.sav), by the map's rule
        // (SaveLoadDecision::PickMostRecentSlot): its index, with its bytes in `bytes`; -1 when none is a save.
        int PickNewest(const std::vector<std::string>& folders, std::vector<uint8_t>& bytes)
        {
            std::vector<SaveLoadDecision::SlotCandidate> slots(folders.size());
            for (size_t i = 0; i < folders.size(); i++)
            {
                slots[i].slot = static_cast<int>(i);
                slots[i].timestamp = CaptionTime(folders[i] + "/caption.sav");
            }
            SaveLoadDecision::SlotRule rule = SaveLoadDecision::SlotRule::None;
            const int pick = SaveLoadDecision::PickMostRecentSlot(slots, [&folders](int i)
            {
                std::vector<uint8_t> save;
                SaveParser::ParsedSaveState parsed;
                return ReadFile(folders[i] + "/game_data.sav", save) &&
                       SaveParser::ParseSaveBuffer(save.data(), save.size(), parsed) ? parsed.playtime : 0u;
            }, &rule);
            if (pick < 0 || !ReadFile(folders[pick] + "/game_data.sav", bytes))
                return -1;
            Log((rule == SaveLoadDecision::SlotRule::ByDate ? "The newest save by date: " : "The newest save by playtime: ") +
                folders[pick]);
            return pick;
        }

        bool FindUser(AccountUid& uid)
        {
            if (R_FAILED(accountInitialize(AccountServiceType_Administrator)))
            {
                Log("accountInitialize() failed");
                return false;
            }
            bool ok = R_SUCCEEDED(accountGetLastOpenedUser(&uid)) && accountUidIsValid(&uid);
            if (!ok)
                ok = R_SUCCEEDED(accountGetPreselectedUser(&uid)) && accountUidIsValid(&uid);
            if (!ok)
            {
                PselUserSelectionSettings settings;
                memset(&settings, 0, sizeof(settings));
                ok = R_SUCCEEDED(pselShowUserSelector(&uid, &settings)) && accountUidIsValid(&uid);
            }
            accountExit();
            return ok;
        }

        std::string ProfileFolder(const AccountUid& uid)
        {
            // Same naming as BotW Unexplored's backups.
            char buf[64];
            snprintf(buf, sizeof(buf), "%llu - %llu", static_cast<unsigned long long>(uid.uid[0]),
                     static_cast<unsigned long long>(uid.uid[1]));
            return buf;
        }

        void KeepCopy(const Loaded& loaded, const std::vector<uint8_t>& caption, const std::string& profile)
        {
            mkdir("sdmc:/switch", 0777);
            mkdir(AppFolder, 0777);
            mkdir(CopyFolder, 0777);
            const std::string folder = std::string(CopyFolder) + "/" + profile;
            mkdir(folder.c_str(), 0777);
            if (!WriteFile(folder + "/game_data.sav", loaded.bytes))
                Log("Could not keep a copy of the save");
            if (!caption.empty() && !WriteFile(folder + "/caption.sav", caption))
                Log("Could not keep a copy of caption.sav");
        }

        // BotW running behind this app: its flags and pouch as they are now, made into a save (LiveSave). With the
        // Album open the game is paused, so what is read stays true while this app is on the screen.
        bool LoadLive(Loaded& out)
        {
            std::string message;
            if (GameMemory::Open(message) != GameMemory::Status::Ready)
            {
                out.liveMessage = message;
                Log("LIVE: not available:", message);
                return false;
            }
            Compendium::LiveSave live;
            LiveGameData::Options options;
            options.f32 = true; // StaminaMax
            options.arrays = Compendium::LiveArrays();
            options.arrayCount = Compendium::LiveArrayCount();
            LiveGameData::Report report;
            const bool scanned = LiveGameData::Scan(GameMemory::Reader(), GameMemory::MainBase(), LiveGameData::Botw160(),
                                                    live, report, options);
            GameMemory::Close();
            std::istringstream details(report.details);
            for (std::string line; std::getline(details, line);)
                Log("LIVE: " + line);

            std::string why;
            if (!scanned)
                why = report.error;
            else if (!report.f32)
                why = "the game's stamina could not be read";
            else if (report.arraysFound != Compendium::LiveArrayCount())
                why = "the game's pouch could not be read";
            else if (!live.Build(out.bytes, why))
                out.bytes.clear();
            if (!why.empty())
            {
                out.liveMessage = why;
                Log("LIVE: not used:", why);
                return false;
            }
            out.kind = Kind::Live;
            out.slot = -1;
            out.saveTime = 0;
            Log("LIVE: read from the running game, records", static_cast<int>(live.RecordCount()));
            return true;
        }

        // The newest copy among BotW Unexplored's (any slot; the BotW Companion's map keeps them there) and this app's.
        void LoadCopy(const std::string& profile, Loaded& out)
        {
            std::vector<std::string> folders;
            for (int slot = 0; slot <= LastSlot; slot++)
                folders.push_back("sdmc:/switch/botw-unexplored/saves/" + profile + "/" + std::to_string(slot));
            folders.push_back(std::string(CopyFolder) + "/" + profile); // after them; of Normal Mode (see Load)
            const int pick = PickNewest(folders, out.bytes);
            if (pick < 0)
                return;
            out.kind = pick <= LastSlot ? Kind::UnexploredCopy : Kind::Copy;
            out.slot = pick <= LastSlot ? pick : -1;
            out.saveTime = CaptionTime(folders[pick] + "/caption.sav");
            out.normalMode = out.slot <= 5;
        }
    }

    const char* KindText(Kind kind)
    {
        switch (kind)
        {
        case Kind::Game: return "Save read from the game";
        case Kind::Live: return "Live from the game";
        case Kind::Copy: return "Copy of the save on the SD card";
        case Kind::UnexploredCopy: return "BotW Unexplored's copy of the save";
        default: return "No save";
        }
    }

#ifdef BOTW_COMPANION
    namespace
    {
        // The BotW Companion: what the map has just read (SaveShare), without mounting the save or scanning the game's
        // memory again. False when the map shared nothing: the tabs then read by themselves.
        bool LoadShared(Loaded& out)
        {
            const SaveShare::Shared& shared = SaveShare::Get();
            switch (shared.from)
            {
            case SaveShare::From::Save:
                out.kind = Kind::Game;
                out.bytes = shared.bytes;
                out.slot = shared.slot;
                out.saveTime = shared.saveTime;
                out.normalMode = !shared.masterMode;
                Log("The save the map read, slot", shared.slot);
                return true;
            case SaveShare::From::Live:
                out.kind = Kind::Live;
                out.gameRunning = true;
                out.bytes = shared.bytes;
                out.normalMode = !shared.masterMode;
                Log(shared.masterMode ? "LIVE: the save the map's scan made, Master Mode"
                                      : "LIVE: the save the map's scan made, Normal Mode");
                return true;
            case SaveShare::From::LiveFailed:
                out.gameRunning = true;
                out.liveMessage = shared.message;
                Log("LIVE: not from the map's scan:", shared.message);
                if (!shared.copy.empty())
                {
                    // The copy the map shows, not one picked again
                    out.kind = Kind::UnexploredCopy;
                    out.bytes = shared.copy;
                    out.slot = shared.copySlot;
                    out.saveTime = shared.copyTime;
                    out.normalMode = shared.copySlot >= 0 && shared.copySlot <= 5;
                }
                else
                    LoadCopy(shared.profile, out);
                if (out.kind == Kind::None)
                {
                    out.message = "BotW is open and there is no copy of the save yet: open this app once with the game "
                                  "closed";
                    Log(out.message);
                }
                else
                {
                    Log("Using a copy of the save:", KindText(out.kind));
                }
                return true;
            default:
                return false;
            }
        }
    }
#endif

    Loaded Load()
    {
        Loaded out;
#ifdef BOTW_COMPANION
        if (LoadShared(out))
            return out;
#endif
        AccountUid uid;
        memset(&uid, 0, sizeof(uid));
        if (!FindUser(uid))
        {
            out.message = "No user profile selected";
            Log(out.message);
            return out;
        }
        const std::string profile = ProfileFolder(uid);

        if (R_SUCCEEDED(fsdevMountSaveDataReadOnly("save", BotwId, uid)))
        {
            std::vector<std::string> folders;
            for (int i = 0; i <= LastSlot; i++)
                folders.push_back("save:/" + std::to_string(i));
            const int slot = PickNewest(folders, out.bytes);
            std::vector<uint8_t> caption;
            if (slot >= 0)
            {
                ReadFile(folders[slot] + "/caption.sav", caption);
                out.kind = Kind::Game;
                out.slot = slot;
                out.saveTime = SaveParser::CaptionTime(caption.data(), caption.size());
                out.normalMode = slot <= 5;
            }
            fsdevUnmountDevice("save");
            if (out.kind == Kind::Game)
            {
                Log("Read the save from the game, slot", slot);
                if (out.normalMode) // the copy does not tell its slot
                    KeepCopy(out, caption, profile);
                return out;
            }
            out.message = "This profile has no Breath of the Wild save";
            Log(out.message);
            return out;
        }

        // The save is locked while BotW runs (or the user has none): the game's memory, else a copy.
        out.gameRunning = true;
        if (LoadLive(out))
            return out;
        LoadCopy(profile, out);
        if (out.kind == Kind::None)
        {
            out.message = "BotW is open and there is no copy of the save yet: open this app once with the game closed";
            Log(out.message);
        }
        else
        {
            Log("Using a copy of the save:", KindText(out.kind));
        }
        return out;
    }
}
