#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Reserve.h"
#include "SaveFile.h"

// The armor view of the Reserve (BotW Companion 0.2.2, the layout chosen by the user on 01/12: a list in groups by what
// can be done with each piece). Every piece of armor, what the save says of it, and where a missing one is got.
namespace Compendium
{
    constexpr int MaxArmorLevels = 6;
    constexpr int MaxSourcePoints = 8; // the most a source has: the merchant who moves around
    constexpr int ArmorTextLength = 96;

    enum class ArmorKind : uint8_t
    {
        Shop,
        Oven,
        Chest,
        Shrine,
        Quest,
        Amiibo,
        Dlc,
        Other,
    };

    struct ArmorSource
    {
        uint32_t piece = 0; // the actor of the piece's lowest level
        ArmorKind kind = ArmorKind::Other;
        int pointCount = 0; // where on the map, nearest Link first when the app goes there
        float x[MaxSourcePoints] = {};
        float z[MaxSourcePoints] = {};
        char text[ArmorTextLength] = {}; // "who · where", in English
    };

    struct ArmorEffect
    {
        uint32_t piece = 0;
        char text[64] = {};
    };

    // The ARMORSRC and ARMORFX lines of cook-data.txt (compendium/tools/armor_sources.py). A file without them loads:
    // the view then has no sources and no effects.
    class ArmorData
    {
    public:
        bool Load(const char* text, size_t size, char* error, size_t errorSize);
        const char* Effect(uint32_t piece) const; // "" when it has none

        std::vector<ArmorSource> sources; // in the file's order
        std::vector<ArmorEffect> effects;
    };

    // What can be done with a piece, in the order of the list's groups.
    enum class ArmorState : uint8_t
    {
        UpgradeNow, // in the pouch, the next level's fairy restored and its materials in the pouch
        Short,      // in the pouch, the fairy restored, short of a material
        NeedsFairy, // the next level needs another Great Fairy
        Missing,    // never had
        NotCarried, // had (its IsGet_ flag), not in the pouch now
        Complete,   // in the pouch at its top level, or a piece with no upgrades
        Count,
    };

    struct ArmorPiece
    {
        // The actor of its lowest level, the first by name when two share the piece's name (the Snow Boots), which is
        // the one its ARMORSRC and ARMORFX lines name
        uint32_t hash = 0;
        const ArmorEntry* levels[MaxArmorLevels] = {};  // the actors of each level, from cook-data's ARMOR lines
        // Another actor of the same name that counts as the first level (Armor_140_Lower, the Snow Boots with no
        // upgrades, beside Armor_141_Lower, whose levels are these); null for every other piece
        const ArmorEntry* firstToo = nullptr;
        int levelCount = 0;
        int slot = 0;  // 0 head, 1 body, 2 legs
        int ever = -1; // the best level ever had (-1 never)
        int now = -1;  // the best level in the pouch (-1 not there)
        ArmorState state = ArmorState::Missing;
        // Ready, but a material of the next level is also needed by other pieces ready to go up, and the pouch has not
        // enough for all of them at once.
        bool sharesMaterials = false;

        int MaxStars() const { return levelCount - 1; }
    };

    struct ArmorPlan
    {
        std::vector<ArmorPiece> pieces; // by actor name: the pieces of a set together, head, body, legs
        int had = 0;                     // pieces ever had
        int stars = 0;                   // the stars of those, at the best level had
        int maxStars = 0;                // of every piece
        int ready = 0;                   // pieces that can go up a star now, each on its own
        int readyAtOnce = 0;             // of those, how many the pouch's materials cover all together
    };

    // The pieces are those of the generator (armor_sources.py): the lowest level of each chain with an English name, not
    // a second look of a piece ("_B"), one per name (two lowest levels of one name are one piece, with the longer
    // chain: the Snow Boots, 0.2.12). `fairies`: the Great Fairies restored (a star N needs N of them).
    void PlanArmor(const ReserveData& data, const SaveFile& save, const PouchItem* pouch, int pouchCount, int fairies,
                   ArmorPlan& out);
}
