#pragma once

#include <cstdint>

#include "Cook.h"
#include "CookData.h"
#include "Search.h"

// What to do with free materials to get the most rupees.
//
// A cooked dish sells for the sum of its ingredients' prices times 1.5 to 2.8 (one to five items), rounded up to ten
// and capped at what they cost to buy. Five items is always the best multiplier, but monster parts only make a dish
// (an elixir) with a critter, so the critters set how many monster parts can be cooked. Ore, dragon parts and star
// fragments are worth 2 or 1 in a pot: they are sold as they are.
//
// Two critters make what no shop sells, yellow hearts and extra stamina: the plan can keep them out of the pots.
namespace Compendium
{
    constexpr int MaxSalePots = 60;   // the pouch holds 60 dishes
    constexpr int MaxRawSales = 64;
    constexpr int MaxKeptCritters = 8;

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
        RawSale kept[MaxKeptCritters]; // free critters left out of the pots (`keepPrized`); not in any total
        // Free food (fruit, mushrooms, meat, fish, herbs...): no elixir takes it, so it sells as it is
        int foodItems = 0;
        int32_t foodTotal = 0;
    };

    // A critter whose dishes give yellow hearts or extra stamina.
    bool IsPrizedCritter(const Actor& actor);

    // `free`: what is left after the reserve. `potLimit`: dishes the pouch can still take. `keepPrized`: leave the
    // prized critters out of the pots.
    void PlanSale(const CookData& data, const StockItem* free, int freeCount, int potLimit, SalePlan& out,
                  bool keepPrized = false);
}
