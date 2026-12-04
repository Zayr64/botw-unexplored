#pragma once

#include <cstdint>

#include "Cook.h"
#include "CookData.h"
#include "Search.h"

// What to do with free materials to get the most rupees.
//
// A cooked dish sells for the sum of its ingredients' prices times 1.5 to 2.8 (one to five items), rounded up to ten
// and capped at what they cost to buy. Five items is always the best multiplier, but monster parts only make a dish
// (an elixir) with a critter, so the critters set how many monster parts can be cooked. Food (fruit, mushrooms, meat,
// fish, herbs...) is cooked five of a kind when the dish sells for more than the five as they are, what is left of each
// kind five to a pot together (0.2.9; until then it was sold as it is): seasonings alone (salt, rice, wheat,
// butter...) do not, and sell as they are. Ore, dragon
// parts and star fragments are worth 2 or 1 in a pot: they are sold as they are. A fairy is never sold: it saves Link.
//
// Two critters make what no shop sells, yellow hearts and extra stamina: the plan can keep them out of the pots. What
// the player's own dishes take is kept out of everything (`keep`).
namespace Compendium
{
    constexpr int PouchDishes = 60;   // the pouch holds 60 dishes: more pots are cooked and sold in more trips
    constexpr int MaxSalePots = 512;  // every pot of the plan, over all the trips
    constexpr int MaxRawSales = 128;
    constexpr int MaxKeptItems = 64;

    struct SalePot
    {
        uint32_t items[5] = {};
        int itemCount = 0;
        int32_t price = 0;    // the dish
        int32_t rawPrice = 0; // the same items sold as they are
    };

    struct RawSale
    {
        uint32_t item = 0;
        int32_t count = 0;
        int32_t price = 0;    // count x selling price
    };

    struct SalePlan
    {
        int potCount = 0;
        SalePot pots[MaxSalePots];
        int32_t cookedTotal = 0;
        int32_t cookedRawTotal = 0;
        int partsLeft = 0;          // free monster parts with no critter to cook them with
        int32_t partsLeftRaw = 0;
        int partsLeftKinds = 0;
        RawSale partsLeftList[MaxRawSales]; // those parts by kind, sold as they are, most valuable first
        int rawCount = 0;
        RawSale raw[MaxRawSales];   // free items best sold as they are, most valuable first
        int32_t rawTotal = 0;
        int keptCount = 0;
        RawSale kept[MaxKeptItems]; // free critters left out of the pots (`keepPrized`); not in any total
        int dishKeptCount = 0;
        RawSale dishKept[MaxKeptItems]; // what the player's dishes take (`keep`), most valuable first; not in any total
    };

    // Monster parts cooked with critters bought: one for up to four parts.
    struct CritterBuy
    {
        int critters = 0;
        int32_t cost = 0;   // what the critters cost
        int32_t cooked = 0; // the elixirs
    };

    // A critter whose dishes give yellow hearts or extra stamina.
    bool IsPrizedCritter(const Actor& actor);

    // The critter never cooked for a sale: a fairy, which saves Link.
    bool IsFairy(const Actor& actor);

    // `free`: what is left after the reserve. `potLimit`: the pots to plan at most (the most valuable first; the rest
    // sells as it is). `keepPrized`: leave the prized critters out of the pots. `keep`: held back for the player's own
    // dishes, taken from `free` first.
    void PlanSale(const CookData& data, const StockItem* free, int freeCount, int potLimit, SalePlan& out,
                  bool keepPrized = false, const StockItem* keep = nullptr, int keepCount = 0);

    // The plan's monster parts left, cooked with `critter` bought: the most valuable parts first, four to a pot.
    CritterBuy BuyCritters(const CookData& data, const SalePlan& plan, const Actor& critter);
}
