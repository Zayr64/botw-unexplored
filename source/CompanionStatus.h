#pragma once

#include "BloodMoon.h"

// BotW Companion: what changes while playing and fits in the header (01/12): the next Blood Moon, the fairies and,
// until a tab has read the save, the rupees.
//
// The fairies, from the game's files and code and the zeldaret/botw decomp: with the flag FairyCountCheck on, the
// automatic placement of insects makes no fairy (event flow AutoPlacement_Insect), and neither do the objects of the map
// and those made by name (act::shouldSkipSpawnFairy). When the game updates the pouch it turns the flag on with
// CreateFairyLimitCount fairies or more, and off with fewer (read in the 1.9.0 executable; the parameter, 3, is in its
// GlobalParameter.bgparamlist). The decomp of 1.5.0 has the same parameter. It is not the most the pouch can hold: the
// user's saves, of 1.6.0, have 4 with the flag on, and off with none. The log has the game's flag, to compare.
namespace CompanionStatus
{
    constexpr int FairyLimit = 3; // CreateFairyLimitCount

    struct Status
    {
        BloodMoon::Estimate moon;
        bool hasFairies = false;     // the pouch and the flag could be read
        int fairies = 0;             // in the pouch
        bool fairiesStopped = false; // FairyCountCheck: no more appear until some are used (for the log)
        bool hasRupees = false;
        int rupees = 0; // CurrentRupee, for the header until a tab has read the save (0.2.8)
    };

    // Of what the map shows (SavefileIO and SaveShare); worked out again only after another read.
    const Status& Get();
}
