#pragma once

#include <vector>

#include "CookData.h"
#include "SaveFile.h"
#include "Search.h"

// The dishes never made (0.2.17): the game keeps, for each dish, a flag that it was once in the pouch
// (IsGet_Item_Cook_*), without its effect: every elixir is one dish. Dubious Food and Rock-Hard Food are left out.
namespace Compendium
{
    struct DishCount
    {
        int made = 0;
        int all = 0; // every dish a recipe gives, but the two failures
    };

    // False for a dish without a flag of its own in the save.
    bool NeverMade(const CookData& data, const SaveFile& save, uint32_t dish);
    DishCount CountDishes(const CookData& data, const SaveFile& save);

    // Of the dishes never made, those the stock can make now, each with the cheapest ingredients found, the cheapest
    // first. Every one is cooked with the game's rules (Cook), so another recipe never takes its place.
    std::vector<FoundDish> FindNewDishes(const CookData& data, const SaveFile& save, const StockItem* stock, int stockCount,
                                         int& evaluated);
}
