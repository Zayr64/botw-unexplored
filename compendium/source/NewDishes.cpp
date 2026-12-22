#include "NewDishes.h"

#include <algorithm>
#include <cstdio>

namespace Compendium
{
    namespace
    {
        constexpr int SlotChoices = 5; // the cheapest ingredients tried in each slot: a recipe may ask for four that differ

        bool IsFailure(const CookData& data, uint32_t dish)
        {
            static const uint32_t rockHard = Crc32("Item_Cook_O_02");
            return dish == data.failActor || dish == rockHard;
        }

        std::vector<uint32_t> Results(const CookData& data)
        {
            std::vector<uint32_t> results;
            for (int i = 0; i < data.recipeCount; i++)
                results.push_back(data.recipes[i].result);
            for (int i = 0; i < data.singleRecipeCount; i++)
                results.push_back(data.singleRecipes[i].result);
            std::sort(results.begin(), results.end());
            results.erase(std::unique(results.begin(), results.end()), results.end());
            results.erase(std::remove_if(results.begin(), results.end(),
                                         [&](uint32_t r) { return IsFailure(data, r) || !data.FindActor(r); }),
                          results.end());
            return results;
        }

        struct Choice
        {
            uint32_t hash;
            int32_t count;
            int32_t price;
        };

        // The cheapest of the stock that fill a slot: by name, or by one of their tags. A fairy is never suggested.
        std::vector<Choice> Fill(const CookData& data, const Slot& slot, bool byTag, const StockItem* stock, int stockCount)
        {
            static const uint32_t fairy = Crc32("Animal_Insect_F");
            std::vector<Choice> fits;
            for (int i = 0; i < stockCount; i++)
            {
                const Actor* a = stock[i].count > 0 && stock[i].hash != fairy ? data.FindActor(stock[i].hash) : nullptr;
                if (!a)
                    continue;
                bool fit = false;
                for (int h = 0; h < slot.count && !fit; h++)
                    fit = byTag ? a->HasTag(slot.hashes[h]) : a->hash == slot.hashes[h];
                if (fit)
                    fits.push_back({a->hash, stock[i].count, a->sellingPrice});
            }
            std::sort(fits.begin(), fits.end(), [](const Choice& a, const Choice& b) {
                return a.price != b.price ? a.price < b.price : a.hash < b.hash;
            });
            if (fits.size() > static_cast<size_t>(SlotChoices))
                fits.resize(SlotChoices);
            return fits;
        }

        // Every way to fill the slots within the stock; keeps the cheapest that gives `dish`.
        void Try(const CookData& data, uint32_t dish, const std::vector<std::vector<Choice>>& slots, FoundDish& pot,
                 FoundDish& best, int& evaluated)
        {
            const size_t at = static_cast<size_t>(pot.itemCount);
            if (at == slots.size())
            {
                evaluated++;
                pot.result = Cook(data, pot.items, pot.itemCount);
                if (pot.result.actor == dish && !pot.result.failure)
                    best = pot;
                return;
            }
            for (const Choice& c : slots[at])
            {
                if (best.itemCount > 0 && pot.cost + c.price >= best.cost)
                    break; // the others of this slot cost as much or more
                if (std::count(pot.items, pot.items + at, c.hash) >= c.count)
                    continue;
                pot.items[at] = c.hash;
                pot.itemCount++;
                pot.cost += c.price;
                Try(data, dish, slots, pot, best, evaluated);
                pot.cost -= c.price;
                pot.itemCount--;
                pot.items[at] = 0;
            }
        }
    }

    bool NeverMade(const CookData& data, const SaveFile& save, uint32_t dish)
    {
        const Actor* a = data.FindActor(dish);
        if (!a || IsFailure(data, dish))
            return false;
        char flag[NameLength + 8];
        snprintf(flag, sizeof(flag), "IsGet_%s", a->name);
        bool got = true;
        return save.GetBool(flag, got) && !got;
    }

    DishCount CountDishes(const CookData& data, const SaveFile& save)
    {
        DishCount count;
        for (const uint32_t dish : Results(data))
        {
            count.all++;
            count.made += !NeverMade(data, save, dish);
        }
        return count;
    }

    std::vector<FoundDish> FindNewDishes(const CookData& data, const SaveFile& save, const StockItem* stock, int stockCount,
                                         int& evaluated)
    {
        std::vector<FoundDish> found;
        for (const uint32_t dish : Results(data))
        {
            if (!NeverMade(data, save, dish))
                continue;
            FoundDish best;
            const auto tryRecipe = [&](const std::vector<std::vector<Choice>>& slots) {
                for (const std::vector<Choice>& slot : slots)
                    if (slot.empty())
                        return;
                FoundDish pot;
                if (!slots.empty() && slots.size() <= static_cast<size_t>(MaxSlots))
                    Try(data, dish, slots, pot, best, evaluated);
            };
            for (int i = 0; i < data.recipeCount; i++)
            {
                const Recipe& r = data.recipes[i];
                if (r.result != dish)
                    continue;
                std::vector<std::vector<Choice>> slots;
                for (int k = 0; k < r.actorSlotCount; k++)
                    slots.push_back(Fill(data, r.actorSlots[k], false, stock, stockCount));
                for (int k = 0; k < r.tagSlotCount; k++)
                    slots.push_back(Fill(data, r.tagSlots[k], true, stock, stockCount));
                tryRecipe(slots);
            }
            for (int i = 0; i < data.singleRecipeCount; i++)
            {
                const SingleRecipe& r = data.singleRecipes[i];
                if (r.result != dish)
                    continue;
                const auto times = [&](const std::vector<Choice>& one) { // the same ingredient, as many as it asks for
                    std::vector<std::vector<Choice>> slots;
                    for (int n = 0; n < std::max(1, static_cast<int>(r.num)); n++)
                        slots.push_back(one);
                    return slots;
                };
                for (const bool byTag : {false, true})
                    for (const Choice& c : Fill(data, byTag ? r.tags : r.actors, byTag, stock, stockCount))
                        tryRecipe(times({c}));
            }
            if (best.itemCount > 0)
                found.push_back(best);
        }
        std::stable_sort(found.begin(), found.end(), [](const FoundDish& a, const FoundDish& b) { return a.cost < b.cost; });
        return found;
    }
}
