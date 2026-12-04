#include "Sale.h"

#include <algorithm>
#include <vector>

namespace Compendium
{
    namespace
    {
        constexpr int MaxKinds = 160;

        struct Kind
        {
            const Actor* actor = nullptr;
            int32_t count = 0;
        };

        // The most rupees first.
        void SortSales(RawSale* sales, int n)
        {
            for (int i = 1; i < n; i++)
            {
                RawSale tmp = sales[i];
                int j = i - 1;
                while (j >= 0 && sales[j].price < tmp.price)
                {
                    sales[j + 1] = sales[j];
                    j--;
                }
                sales[j + 1] = tmp;
            }
        }

        // Most valuable first.
        void SortByPrice(Kind* kinds, int n)
        {
            for (int i = 1; i < n; i++)
            {
                Kind tmp = kinds[i];
                int j = i - 1;
                while (j >= 0 && kinds[j].actor->sellingPrice < tmp.actor->sellingPrice)
                {
                    kinds[j + 1] = kinds[j];
                    j--;
                }
                kinds[j + 1] = tmp;
            }
        }
    }

    bool IsPrizedCritter(const Actor& actor)
    {
        return actor.HasTag(Tags::CookInsect()) && (actor.effectType == LifeMaxUp || actor.effectType == ExGutsMaxUp);
    }

    bool IsFairy(const Actor& actor)
    {
        static const uint32_t fairy = Crc32("Animal_Insect_F"); // no CookInsect tag: until 0.2.9 it was sold as food
        return actor.hash == fairy;
    }

    namespace
    {
        void AddRaw(SalePlan& out, const Actor& a, int32_t count)
        {
            for (int i = 0; i < out.rawCount; i++)
            {
                if (out.raw[i].item == a.hash)
                {
                    out.raw[i].count += count;
                    out.raw[i].price += count * a.sellingPrice;
                    out.rawTotal += count * a.sellingPrice;
                    return;
                }
            }
            if (out.rawCount >= MaxRawSales)
                return;
            RawSale& r = out.raw[out.rawCount++];
            r.item = a.hash;
            r.count = count;
            r.price = count * a.sellingPrice;
            out.rawTotal += r.price;
        }

        void AddPot(SalePlan& out, const SalePot& pot)
        {
            out.pots[out.potCount++] = pot;
            out.cookedTotal += pot.price;
            out.cookedRawTotal += pot.rawPrice;
        }
    }

    void PlanSale(const CookData& data, const StockItem* free, int freeCount, int potLimit, SalePlan& out,
                  bool keepPrized, const StockItem* keep, int keepCount)
    {
        out = SalePlan();
        Kind parts[MaxKinds];
        int partKinds = 0;
        Kind critters[MaxKinds];
        int critterKinds = 0;
        Kind food[MaxKinds];
        int foodKinds = 0;
        if (potLimit > MaxSalePots)
            potLimit = MaxSalePots;

        for (int i = 0; i < freeCount; i++)
        {
            if (free[i].count <= 0)
                continue;
            const Actor* a = data.FindActor(free[i].hash);
            if (!a || !a->hasSellingPrice || IsFairy(*a))
                continue;
            int32_t count = free[i].count;
            // The player's dishes first: what they take is not sold
            int32_t held = 0;
            for (int k = 0; k < keepCount; k++)
                if (keep[k].hash == a->hash)
                    held += keep[k].count;
            held = std::min(held, count);
            if (held > 0 && out.dishKeptCount < MaxKeptItems)
            {
                RawSale& r = out.dishKept[out.dishKeptCount++];
                r.item = a->hash;
                r.count = held;
                r.price = held * a->sellingPrice;
                count -= held;
            }
            if (count <= 0)
                continue;
            if (a->HasTag(Tags::CookOre()) || a->HasTag(Tags::CookLowPrice()))
                AddRaw(out, *a, count);
            else if (a->HasTag(Tags::CookEnemy()) && a->hash != data.monsterExtract && partKinds < MaxKinds)
            {
                parts[partKinds].actor = a;
                parts[partKinds].count = count;
                partKinds++;
            }
            else if (keepPrized && IsPrizedCritter(*a))
            {
                if (out.keptCount < MaxKeptItems)
                {
                    RawSale& r = out.kept[out.keptCount++];
                    r.item = a->hash;
                    r.count = count;
                    r.price = count * a->sellingPrice;
                }
            }
            else if (a->HasTag(Tags::CookInsect()) && critterKinds < MaxKinds)
            {
                critters[critterKinds].actor = a;
                critters[critterKinds].count = count;
                critterKinds++;
            }
            else if (!a->HasTag(Tags::CookInsect()) && !a->HasTag(Tags::CookEnemy()) && foodKinds < MaxKinds)
            {
                food[foodKinds].actor = a;
                food[foodKinds].count = count;
                foodKinds++;
            }
        }
        SortByPrice(parts, partKinds);
        SortByPrice(critters, critterKinds);

        // Each pot: the most valuable critter left and the four most valuable parts left.
        int p = 0;
        int k = 0;
        while (out.potCount < potLimit)
        {
            while (k < critterKinds && critters[k].count == 0)
                k++;
            while (p < partKinds && parts[p].count == 0)
                p++;
            if (k >= critterKinds || p >= partKinds)
                break;
            SalePot pot;
            pot.items[pot.itemCount++] = critters[k].actor->hash;
            pot.rawPrice += critters[k].actor->sellingPrice;
            critters[k].count--;
            for (int q = p; q < partKinds && pot.itemCount < 5; q++)
            {
                while (parts[q].count > 0 && pot.itemCount < 5)
                {
                    pot.items[pot.itemCount++] = parts[q].actor->hash;
                    pot.rawPrice += parts[q].actor->sellingPrice;
                    parts[q].count--;
                }
            }
            const CookResult r = Cook(data, pot.items, pot.itemCount);
            pot.price = r.failure ? 2 : r.price;
            AddPot(out, pot);
        }
        // A critter no part was left for sells as it is
        for (int c = 0; c < critterKinds; c++)
            if (critters[c].count > 0)
                AddRaw(out, *critters[c].actor, critters[c].count);

        // Food: five of a kind to a pot, when the dish sells for more than the five as they are; what is left of each
        // kind goes together, five to a pot, the most valuable first (a pot of two sold for a few rupees more is not
        // worth a place in the pouch). The pots that add the most first, while there is room in the plan.
        std::vector<SalePot> foodPots;
        std::vector<const Actor*> rest;
        auto cookPot = [&](SalePot& pot) {
            const CookResult r = Cook(data, pot.items, pot.itemCount);
            pot.price = r.failure ? 0 : r.price;
            return pot.price > pot.rawPrice;
        };
        for (int f = 0; f < foodKinds; f++)
        {
            const Actor& a = *food[f].actor;
            SalePot pot;
            for (int i = 0; i < 5; i++)
                pot.items[pot.itemCount++] = a.hash;
            pot.rawPrice = 5 * a.sellingPrice;
            if (!cookPot(pot))
            {
                AddRaw(out, a, food[f].count); // salt, rice, wheat, butter...: nothing alone
                continue;
            }
            for (int32_t n = food[f].count / 5; n > 0; n--)
                foodPots.push_back(pot);
            rest.insert(rest.end(), static_cast<size_t>(food[f].count % 5), &a);
        }
        std::stable_sort(rest.begin(), rest.end(),
                         [](const Actor* x, const Actor* y) { return x->sellingPrice > y->sellingPrice; });
        for (size_t i = 0; i < rest.size(); i += 5)
        {
            SalePot pot;
            for (size_t j = i; j < rest.size() && j < i + 5; j++)
            {
                pot.items[pot.itemCount++] = rest[j]->hash;
                pot.rawPrice += rest[j]->sellingPrice;
            }
            if (cookPot(pot))
                foodPots.push_back(pot);
            else
                for (int j = 0; j < pot.itemCount; j++)
                    AddRaw(out, *data.FindActor(pot.items[j]), 1);
        }
        std::stable_sort(foodPots.begin(), foodPots.end(), [](const SalePot& x, const SalePot& y) {
            return x.price - x.rawPrice > y.price - y.rawPrice;
        });
        for (const SalePot& pot : foodPots)
        {
            if (out.potCount < potLimit)
                AddPot(out, pot);
            else
                for (int j = 0; j < pot.itemCount; j++)
                    AddRaw(out, *data.FindActor(pot.items[j]), 1);
        }
        for (int q = 0; q < partKinds; q++)
        {
            out.partsLeft += parts[q].count;
            out.partsLeftRaw += parts[q].count * parts[q].actor->sellingPrice;
            if (parts[q].count > 0 && out.partsLeftKinds < MaxRawSales)
            {
                RawSale& r = out.partsLeftList[out.partsLeftKinds++];
                r.item = parts[q].actor->hash;
                r.count = parts[q].count;
                r.price = parts[q].count * parts[q].actor->sellingPrice;
            }
        }
        SortSales(out.partsLeftList, out.partsLeftKinds);

        // Raw sales, most valuable first.
        SortSales(out.raw, out.rawCount);
        SortSales(out.dishKept, out.dishKeptCount);
    }

    CritterBuy BuyCritters(const CookData& data, const SalePlan& plan, const Actor& critter)
    {
        CritterBuy buy;
        // Each part once, by its price
        std::vector<const Actor*> parts;
        for (int i = 0; i < plan.partsLeftKinds; i++)
        {
            const Actor* a = data.FindActor(plan.partsLeftList[i].item);
            if (a)
                parts.insert(parts.end(), static_cast<size_t>(plan.partsLeftList[i].count), a);
        }
        std::stable_sort(parts.begin(), parts.end(),
                         [](const Actor* x, const Actor* y) { return x->sellingPrice > y->sellingPrice; });
        for (size_t i = 0; i < parts.size(); i += 4)
        {
            uint32_t items[5] = {critter.hash};
            int n = 1;
            for (size_t j = i; j < parts.size() && j < i + 4; j++)
                items[n++] = parts[j]->hash;
            const CookResult r = Cook(data, items, n);
            buy.critters++;
            buy.cost += critter.buyingPrice;
            buy.cooked += r.failure ? 2 : r.price;
        }
        return buy;
    }
}
