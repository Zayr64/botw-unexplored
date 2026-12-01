#pragma once

#include "BloodMoon.h"

// BotW Companion: what changes while playing and fits in the header (01/12): the next Blood Moon and the fairies.
//
// The fairies, from the game's files and the zeldaret/botw decomp: the automatic placement of insects asks for the flag
// FairyCountCheck to be off before a fairy (event flow AutoPlacement_Insect), and the code has a check with the same
// flag for the fairies of the map and for those made by name (act::shouldSkipSpawnFairy; its callers and the code that
// turns the flag on are not decompiled yet). In the user's saves it is off with no fairy in the pouch and on with 3 and
// 4; the players' rule is "two or fewer". The app reads the flag itself and needs no number.
namespace CompanionStatus
{
    struct Status
    {
        BloodMoon::Estimate moon;
        bool hasFairies = false;     // the pouch and the flag could be read
        int fairies = 0;             // in the pouch
        bool fairiesStopped = false; // FairyCountCheck: no more appear until some are used
    };

    // Of what the map shows (SavefileIO and SaveShare); worked out again only after another read.
    const Status& Get();
}
