#ifdef BOTW_COMPANION
#include "CompanionStatus.h"

#include <cstring>
#include <vector>

#include "Log.h"
#include "SaveFile.h" // the Compendium's
#include "SavefileIO.h"
#include "SaveShare.h"

const CompanionStatus::Status& CompanionStatus::Get()
{
    static Status status;
    static bool known = false;
    static uint32_t generation = 0;
    if (known && generation == SaveShare::Generation())
        return status;
    known = true;
    generation = SaveShare::Generation();
    status = Status();
    const SavefileIO::SaveState& state = SavefileIO::CurrentState;
    if (!state.loadedSavefile)
        return status;
    status.moon = BloodMoon::Next(state.bloodMoon);

    // The fairies of the same moment as the moon: the game's memory, the copy the map shows or the save.
    const SaveShare::Shared& shared = SaveShare::Get();
    const bool live = state.gameIsRunning && state.liveSynced;
    const std::vector<uint8_t>* bytes = nullptr;
    if (state.gameIsRunning && !live)
        bytes = &shared.copy;
    else if (shared.from == (live ? SaveShare::From::Live : SaveShare::From::Save))
        bytes = &shared.bytes;
    Compendium::SaveFile file;
    const bool loaded = bytes && !bytes->empty() && file.Load(bytes->data(), bytes->size());
    if (loaded)
        status.hasRupees = file.GetS32("CurrentRupee", status.rupees);
    if (loaded && file.GetBool("FairyCountCheck", status.fairiesStopped))
    {
        std::vector<Compendium::PouchItem> pouch(Compendium::PouchSize);
        const int count = file.ReadPouch(pouch.data(), Compendium::PouchSize);
        for (int i = 0; i < count; i++)
            if (std::strcmp(pouch[i].name, "Animal_Insect_F") == 0)
                status.fairies += pouch[i].value;
        status.hasFairies = count > 0;
    }
    // For the log of a test on the console: the estimate can be compared with the game's next Blood Moon.
    const BloodMoon::Estimate& moon = status.moon;
    Log("STATUS: Blood Moon " + std::string(moon.status == BloodMoon::Status::Tonight    ? "tonight"
                                            : moon.status == BloodMoon::Status::Counting ? "counting"
                                                                                         : "unknown") +
        ", minutes of play " + std::to_string(moon.minutesOfPlay) + ", world clock " + std::to_string(moon.hour) + ":" +
        (moon.minute < 10 ? "0" : "") + std::to_string(moon.minute) + "; fairies " +
        (status.hasFairies ? std::to_string(status.fairies) + (status.fairiesStopped ? ", no more appear" : ", more can appear")
                           : std::string("unknown")));
    return status;
}
#endif
