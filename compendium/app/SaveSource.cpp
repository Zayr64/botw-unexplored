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

        // caption.sav keeps the time of the save as a u32 at 0x10.
        uint32_t CaptionTime(const std::string& path)
        {
            std::vector<uint8_t> caption;
            if (!ReadFile(path, caption) || caption.size() < 0x14)
                return 0;
            uint32_t t;
            memcpy(&t, caption.data() + 0x10, sizeof(t));
            return t;
        }

        uint32_t FileTime(const std::string& path)
        {
            struct stat info;
            return stat(path.c_str(), &info) == 0 ? static_cast<uint32_t>(info.st_mtime) : 0;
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

        // The newest copy among this app's and BotW Unexplored's (any slot).
        void LoadCopy(const std::string& profile, Loaded& out)
        {
            struct Candidate
            {
                std::string save;
                std::string caption;
                Kind kind;
                int slot;
            };
            std::vector<Candidate> candidates;
            candidates.push_back({std::string(CopyFolder) + "/" + profile + "/game_data.sav",
                                  std::string(CopyFolder) + "/" + profile + "/caption.sav", Kind::Copy, -1});
            for (int slot = 0; slot <= 5; slot++)
            {
                const std::string dir = "sdmc:/switch/botw-unexplored/saves/" + profile + "/" + std::to_string(slot);
                candidates.push_back({dir + "/game_data.sav", dir + "/caption.sav", Kind::UnexploredCopy, slot});
            }
            uint32_t best = 0;
            for (const Candidate& c : candidates)
            {
                if (FileTime(c.save) == 0)
                    continue;
                uint32_t t = CaptionTime(c.caption);
                const bool fromCaption = t != 0;
                if (!fromCaption)
                    t = FileTime(c.save);
                if (t <= best)
                    continue;
                std::vector<uint8_t> bytes;
                if (!ReadFile(c.save, bytes))
                    continue;
                best = t;
                out.bytes.swap(bytes);
                out.kind = c.kind;
                out.slot = c.slot;
                out.saveTime = fromCaption ? t : 0;
                out.normalMode = true; // slots 0 to 5
            }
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
                out.normalMode = true;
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
            uint32_t newest = 0;
            int slot = -1;
            for (int i = 0; i <= 5; i++)
            {
                const std::string dir = "save:/" + std::to_string(i);
                if (FileTime(dir + "/game_data.sav") == 0 && CaptionTime(dir + "/caption.sav") == 0)
                {
                    // stat() may not report times on the save device: check the file opens instead.
                    FILE* f = fopen((dir + "/game_data.sav").c_str(), "rb");
                    if (!f)
                        continue;
                    fclose(f);
                }
                const uint32_t t = CaptionTime(dir + "/caption.sav");
                if (slot == -1 || t > newest)
                {
                    newest = t;
                    slot = i;
                }
            }
            std::vector<uint8_t> caption;
            if (slot >= 0)
            {
                const std::string dir = "save:/" + std::to_string(slot);
                if (ReadFile(dir + "/game_data.sav", out.bytes))
                {
                    ReadFile(dir + "/caption.sav", caption);
                    out.kind = Kind::Game;
                    out.slot = slot;
                    out.saveTime = newest;
                    out.normalMode = true;
                }
            }
            fsdevUnmountDevice("save");
            if (out.kind == Kind::Game)
            {
                Log("Read the save from the game, slot", slot);
                KeepCopy(out, caption, profile);
                return out;
            }
            out.message = "The user has no BotW save in Normal Mode";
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
