// The Dishes search and the Sell plan on a small made-up cook-data.txt (made-up-cook-data.txt, in this folder), so they
// run without the game's files (in the CI too). Every expected value is worked out by hand from that file; the
// comments show the sums.
//
// Usage: test_search_sale <made-up-cook-data.txt>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "Cook.h"
#include "CookData.h"
#include "Sale.h"
#include "Search.h"

using namespace Compendium;

namespace
{
    int g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        if (!ok)
        {
            g_failures++;
            printf("FAIL: %s\n", what.c_str());
        }
    }

    uint32_t H(const char* name)
    {
        return Crc32(name);
    }

    StockItem Item(const char* name, int32_t count)
    {
        StockItem s;
        s.hash = H(name);
        s.count = count;
        return s;
    }

    CookResult CookNames(const CookData& data, std::initializer_list<const char*> names)
    {
        uint32_t items[5] = {};
        int n = 0;
        for (const char* name : names)
            if (n < 5)
                items[n++] = H(name);
        return Cook(data, items, n);
    }

    // The items of a dish, as names joined by '+', in pot order.
    std::string Names(const CookData& data, const uint32_t* items, int count)
    {
        std::string out;
        for (int i = 0; i < count; i++)
        {
            const Actor* a = data.FindActor(items[i]);
            out += (i ? "+" : "") + std::string(a ? a->name : "?");
        }
        return out;
    }

    std::string Names(const CookData& data, const FoundDish& d)
    {
        return Names(data, d.items, d.itemCount);
    }

    std::string Describe(const CookData& data, const FoundDish& d)
    {
        char buf[256];
        snprintf(buf, sizeof(buf), "%s: cost %d, life %d, effect %d, vitality %d, time %d, price %d",
                 Names(data, d).c_str(), d.cost, d.result.life, static_cast<int>(d.result.effect), d.result.vitality,
                 d.result.time, d.result.price);
        return buf;
    }

    void Loading(const CookData& data)
    {
        Check(data.actorCount == 21 && data.recipeCount == 5 && data.singleRecipeCount == 1,
              "21 actors, 5 recipes, 1 single recipe: " + std::to_string(data.actorCount) + ", " +
                  std::to_string(data.recipeCount) + ", " + std::to_string(data.singleRecipeCount));
        for (int i = 0; i < data.actorCount; i++)
            Check(data.actors[i].hash == Crc32(data.actors[i].name),
                  std::string("the hash of ") + data.actors[i].name + " is the CRC32 of its name");
        const Actor* red = data.FindActorByDisplayName("Red Fruit");
        Check(red && red->hash == H("Fruit_Red") && red->sellingPrice == 3 && red->buyingPrice == 10 &&
                  red->hitPointRecover == 4,
              "Red Fruit read");
    }

    void Cooking(const CookData& data)
    {
        char name[96];
        // One kind of food alone takes the single recipe: 5 x 4 quarters; 5 x 3 rupees x3.0 = 45 -> 50 (buying cap 50)
        CookResult r = CookNames(data, {"Fruit_Red", "Fruit_Red", "Fruit_Red", "Fruit_Red", "Fruit_Red"});
        Check(!r.failure && r.actor == H("Dish_Plate") && r.life == 20 && r.effect == EffectNone && r.price == 50,
              "five Red Fruits: a Plate of 20 quarters for 50");
        // 2 x 3 x1.5 = 9 -> 10
        r = CookNames(data, {"Fruit_Red", "Fruit_Red"});
        Check(r.life == 8 && r.price == 10, "two Red Fruits: 8 quarters for 10");
        // A monster part with food: Dubious, its hearts halved (4 x 0.5 = 2, at least 2), sold for 2
        r = CookNames(data, {"Fruit_Red", "Part_Horn"});
        Check(r.failure && r.actor == H("Dish_Dubious") && r.life == 2 && r.price == 2, "Red Fruit and a Horn: Dubious");
        // Ore with food: the rock dish, 1 quarter, 2 rupees
        r = CookNames(data, {"Fruit_Red", "Stone_Blue"});
        Check(r.failure && r.actor == H("Dish_Rock") && r.life == 1 && r.price == 2, "Red Fruit and a Blue Stone: Rock");
        // Level 1 x 5 = 5, capped at 3; time 30 x 5 items + 40 x 5 with the effect = 350; 25 x3.0 = 75 -> 80
        r = CookNames(data, {"Fruit_Strong", "Fruit_Strong", "Fruit_Strong", "Fruit_Strong", "Fruit_Strong"});
        DishName(data, r, name, sizeof(name));
        Check(r.effect == AttackUp && r.vitality == 3 && r.time == 350 && r.life == 10 && r.price == 80 &&
                  r.critChance == 10 && strcmp(name, "Strong Plate") == 0,
              std::string("five Strong Fruits: ") + name);
        // A spice adds its time: 30 x 2 + 40 + 60 = 160; 7 x1.5 = 10.5 -> 10; two kinds: crit 20%
        r = CookNames(data, {"Fruit_Strong", "Nut_Spice"});
        Check(r.time == 160 && r.price == 10 && r.critChance == 20, "Strong Fruit and a Spice Nut: 160 s");
        // An elixir: level 2; time 3 x 30 (horns) + 30 x 5 + 40 x 2 = 320; 33 x3.0 = 99 -> 100 (cap 2x20 + 3x25)
        r = CookNames(data, {"Bug_Strong", "Bug_Strong", "Part_Horn", "Part_Horn", "Part_Horn"});
        DishName(data, r, name, sizeof(name));
        Check(r.actor == H("Dish_Elixir") && r.vitality == 2 && r.time == 320 && r.life == 0 && r.price == 100 &&
                  strcmp(name, "Strong Elixir") == 0,
              std::string("two Strong Bugs and three Horns: ") + name);
        // A critter alone is Dubious (it needs a monster part)
        r = CookNames(data, {"Bug_Strong", "Bug_Strong"});
        Check(r.failure, "two Strong Bugs alone: Dubious");
        // Stamina: level 2 x 3 = 6, x200 = 1200 (a wheel is 1000)
        r = CookNames(data, {"Herb_Energy", "Herb_Energy", "Herb_Energy"});
        Check(r.effect == GutsRecover && r.vitality == 1200, "three Energy Herbs: 1200");
        // Yellow hearts: 3 x 4.0 = 12 quarters, and as many hearts; 27 x2.0 = 54 -> 60
        r = CookNames(data, {"Fruit_Gold", "Fruit_Gold", "Fruit_Gold"});
        Check(r.effect == LifeMaxUp && r.vitality == 12 && r.life == 12 && r.price == 60, "three Gold Fruits: 12");
        // Four fruits and the salt: 14 x3.0 = 42 -> 50, capped at what they cost to buy, 4 x 10 + 6 = 46
        r = CookNames(data, {"Fruit_Red", "Fruit_Red", "Fruit_Red", "Fruit_Red", "Item_Ore_H"});
        Check(r.price == 46, "four Red Fruits and the salt: 46, " + std::to_string(r.price));
    }

    void Searching(const CookData& data)
    {
        // Attack: Strong Root (level 2, 12 rupees), Strong Fruit (level 1, 5), Red Fruit (no effect) as a helper.
        // The longest level 3 takes five items with the effect (time 350); the cheapest of those is five Strong Fruits
        // (25 rupees, against 32 and 39 with roots). The cheapest level 3 is three Strong Fruits (15; a root and a fruit
        // cost 17).
        const StockItem attack[] = {Item("Fruit_Strong", 5), Item("Root_Strong", 2), Item("Fruit_Red", 5)};
        SearchResult s = FindBestForEffect(data, attack, 3, AttackUp);
        Check(s.found && Names(data, s.best) == "Fruit_Strong+Fruit_Strong+Fruit_Strong+Fruit_Strong+Fruit_Strong" &&
                  s.best.cost == 25 && s.best.result.vitality == 3 && s.best.result.time == 350 &&
                  s.best.result.life == 10 && s.best.result.price == 80,
              "attack, best: " + Describe(data, s.best));
        Check(Names(data, s.cheapest) == "Fruit_Strong+Fruit_Strong+Fruit_Strong" && s.cheapest.cost == 15 &&
                  s.cheapest.result.vitality == 3 && s.cheapest.result.time == 210 && s.cheapest.result.price == 30,
              "attack, cheapest as strong: " + Describe(data, s.cheapest));
        // Three candidates, every pot of 1 to 5 with at most two roots: with r roots, k items take k - r + 1 pots
        // (3 + 6 + 9 + 12 + 15)
        Check(s.evaluated == 45, "attack: 45 pots, " + std::to_string(s.evaluated));
        // Hearts first: two roots and three fruits, 2 x 6 + 3 x 2 = 18 quarters, for 39
        s = FindBestForEffect(data, attack, 3, AttackUp, Ranking::HeartsThenPrice);
        Check(Names(data, s.best) == "Root_Strong+Root_Strong+Fruit_Strong+Fruit_Strong+Fruit_Strong" &&
                  s.best.result.life == 18 && s.best.cost == 39 && s.best.result.time == 350,
              "attack, hearts first: " + Describe(data, s.best));
        Check(!FindBestForEffect(data, attack, 3, Quietness).found, "no stealth dish");

        // Hearts: two Red Fruits reach 8 quarters for 6 rupees; the most is 2 roots and 3 fruits, 24 for 33
        TargetResult t = FindCheapestReaching(data, attack, 3, EffectNone, 8);
        Check(t.reached && Names(data, t.dish) == "Fruit_Red+Fruit_Red" && t.dish.cost == 6 && t.dish.result.life == 8,
              "8 quarters, the cheapest: " + Describe(data, t.dish));
        const SearchResult most = FindMostHearts(data, attack, 3);
        Check(most.found && most.best.result.life == 24 && most.best.cost == 33,
              "the most hearts: " + Describe(data, most.best));
        t = FindCheapestReaching(data, attack, 3, EffectNone, 400);
        Check(t.found && !t.reached && t.dish.result.life == 24, "400 quarters: none, the most instead");

        // Yellow hearts: three Gold Fruits (12, for 27; a Red Fruit more costs more); one reaches 4, for 9
        const StockItem yellow[] = {Item("Fruit_Gold", 3), Item("Fruit_Red", 2)};
        s = FindBestForEffect(data, yellow, 2, LifeMaxUp);
        Check(s.found && Names(data, s.best) == "Fruit_Gold+Fruit_Gold+Fruit_Gold" && s.best.result.vitality == 12 &&
                  s.best.cost == 27 && s.cheapest.cost == 27,
              "yellow hearts: " + Describe(data, s.best));
        t = FindCheapestReaching(data, yellow, 2, LifeMaxUp, 4);
        Check(t.reached && Names(data, t.dish) == "Fruit_Gold" && t.dish.result.vitality == 4 && t.dish.cost == 9,
              "one yellow heart: " + Describe(data, t.dish));

        // Stamina: a wheel (1000) takes three Energy Herbs (1200, for 18)
        const StockItem stamina[] = {Item("Herb_Energy", 4), Item("Fruit_Red", 3)};
        t = FindCheapestReaching(data, stamina, 2, GutsRecover, 1000);
        Check(t.reached && Names(data, t.dish) == "Herb_Energy+Herb_Energy+Herb_Energy" &&
                  t.dish.result.vitality == 1200 && t.dish.cost == 18,
              "a wheel of stamina: " + Describe(data, t.dish));

        // An elixir: both bugs and three horns (level 2, 320 s, 33 rupees); as strong and the cheapest, one horn (19)
        const StockItem elixir[] = {Item("Bug_Strong", 2), Item("Part_Horn", 3)};
        s = FindBestForEffect(data, elixir, 2, AttackUp);
        Check(s.found && Names(data, s.best) == "Bug_Strong+Bug_Strong+Part_Horn+Part_Horn+Part_Horn" &&
                  s.best.result.vitality == 2 && s.best.result.time == 320 && s.best.cost == 33 &&
                  s.best.result.price == 100,
              "attack elixir, best: " + Describe(data, s.best));
        Check(Names(data, s.cheapest) == "Bug_Strong+Bug_Strong+Part_Horn" && s.cheapest.cost == 19 &&
                  s.cheapest.result.time == 200 && s.cheapest.result.price == 40,
              "attack elixir, cheapest as strong: " + Describe(data, s.cheapest));
    }

    bool Has(const RawSale* list, int count, const char* name, int32_t items, int32_t price)
    {
        for (int i = 0; i < count; i++)
            if (list[i].item == H(name))
                return list[i].count == items && list[i].price == price;
        return false;
    }

    void Selling(const CookData& data)
    {
        std::unique_ptr<SalePlan> sale(new SalePlan());
        const StockItem free[] = {Item("Bug_Strong", 1), Item("Part_Fang", 2),       Item("Part_Horn", 3),
                                  Item("Animal_Insect_F", 2), Item("Fruit_Red", 7), Item("Stone_Blue", 2),
                                  Item("Grain_Low", 3), Item("Bug_Gold", 2)};
        // Keeping the critter of yellow hearts: the Strong Bug cooks the four most valuable parts (6 + 2 x 15 + 2 x 7 =
        // 50, x3.0 = 150); one Horn is left. Red Fruits: five (15 -> 50) and the two left together (6 -> 10). The Blue
        // Stones (ore) and the Grain (low price) sell as they are; the fairies are not sold.
        PlanSale(data, free, 8, 60, *sale, true);
        Check(sale->potCount == 3 && Names(data, sale->pots[0].items, sale->pots[0].itemCount) ==
                                         "Bug_Strong+Part_Fang+Part_Fang+Part_Horn+Part_Horn" &&
                  sale->pots[0].price == 150 && sale->pots[0].rawPrice == 50,
              "the elixir pot: " + std::to_string(sale->potCount) + " pots");
        Check(sale->potCount == 3 && sale->pots[1].itemCount == 5 && sale->pots[1].price == 50 &&
                  sale->pots[1].rawPrice == 15 && sale->pots[2].itemCount == 2 && sale->pots[2].price == 10,
              "the fruit pots, the one adding most first");
        Check(sale->cookedTotal == 210 && sale->cookedRawTotal == 71,
              "cooked 210 (71 raw): " + std::to_string(sale->cookedTotal));
        Check(sale->partsLeft == 1 && sale->partsLeftRaw == 7 && sale->partsLeftKinds == 1 &&
                  Has(sale->partsLeftList, sale->partsLeftKinds, "Part_Horn", 1, 7),
              "one Horn left");
        Check(sale->rawCount == 2 && sale->raw[0].item == H("Stone_Blue") && sale->raw[0].price == 80 &&
                  sale->raw[1].item == H("Grain_Low") && sale->raw[1].price == 6 && sale->rawTotal == 86,
              "sold as they are: the stones, then the grain");
        Check(sale->keptCount == 1 && Has(sale->kept, sale->keptCount, "Bug_Gold", 2, 20), "the Gold Bugs kept");
        bool fairy = Has(sale->raw, sale->rawCount, "Animal_Insect_F", 2, 2);
        for (int i = 0; i < sale->potCount; i++)
            for (int j = 0; j < sale->pots[i].itemCount; j++)
                fairy = fairy || sale->pots[i].items[j] == H("Animal_Insect_F");
        Check(!fairy, "no fairy sold");

        // Not kept: the Gold Bugs are worth more, so they take the parts (10 + 30 + 14 = 54, x3.0 = 162 -> 170; then
        // 10 + 7 = 17, x1.5 = 25 -> 30) and the Strong Bug, with no part left, sells as it is (after the grain: equal
        // prices keep their order).
        PlanSale(data, free, 8, 60, *sale, false);
        Check(sale->potCount == 4 && sale->pots[0].items[0] == H("Bug_Gold") && sale->pots[0].price == 170 &&
                  sale->pots[1].itemCount == 2 && sale->pots[1].price == 30 && sale->cookedTotal == 260 &&
                  sale->partsLeft == 0 && sale->keptCount == 0,
              "the Gold Bugs cooked: " + std::to_string(sale->potCount) + " pots, " + std::to_string(sale->cookedTotal));
        Check(sale->rawCount == 3 && sale->raw[2].item == H("Bug_Strong") && sale->raw[2].price == 6 &&
                  sale->rawTotal == 92,
              "the Strong Bug sold as it is");

        // What the player's dishes take stays out: two Red Fruits held, five cooked
        const StockItem keep[] = {Item("Fruit_Red", 2)};
        PlanSale(data, free, 8, 60, *sale, true, keep, 1);
        Check(sale->dishKeptCount == 1 && Has(sale->dishKept, sale->dishKeptCount, "Fruit_Red", 2, 6) &&
                  sale->potCount == 2 && sale->cookedTotal == 200,
              "two Red Fruits kept for a dish");

        // One pot allowed: the elixir; the fruits sell as they are (7 x 3 = 21), between the stones and the grain
        PlanSale(data, free, 8, 1, *sale, true);
        Check(sale->potCount == 1 && sale->rawCount == 3 && sale->raw[1].item == H("Fruit_Red") &&
                  sale->raw[1].count == 7 && sale->raw[1].price == 21 && sale->rawTotal == 107,
              "one pot allowed: " + std::to_string(sale->rawTotal));

        // The salt: with eight fruits, two pots of four and the salt (2 x 46 = 92) beat five and three (50 + 3 x 3,
        // and the salt 2 x 2): the plan looks two pots ahead. With five fruits the salt adds nothing and sells as it is.
        const StockItem salted[] = {Item("Fruit_Red", 8), Item("Item_Ore_H", 2)};
        PlanSale(data, salted, 2, 60, *sale);
        Check(sale->potCount == 2 && sale->pots[0].items[4] == H("Item_Ore_H") && sale->pots[1].items[4] == H("Item_Ore_H") &&
                  sale->pots[0].price == 46 && sale->cookedTotal == 92 && sale->rawCount == 0,
              "eight fruits and two salts: " + std::to_string(sale->cookedTotal));
        const StockItem fewer[] = {Item("Fruit_Red", 5), Item("Item_Ore_H", 2)};
        PlanSale(data, fewer, 2, 60, *sale);
        Check(sale->potCount == 1 && sale->cookedTotal == 50 && sale->rawCount == 1 &&
                  Has(sale->raw, sale->rawCount, "Item_Ore_H", 2, 4),
              "five fruits: the salt sold as it is");
    }
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        printf("usage: test_search_sale <made-up-cook-data.txt>\n");
        return 1;
    }
    std::ifstream in(argv[1], std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::unique_ptr<CookData> data(new CookData());
    char error[128] = {};
    if (text.empty() || !data->Load(text.data(), text.size(), error, sizeof(error)))
    {
        printf("FAIL: %s: %s\n", argv[1], text.empty() ? "not found" : error);
        return 1;
    }
    Loading(*data);
    Cooking(*data);
    Searching(*data);
    Selling(*data);
    if (g_failures)
    {
        printf("search and sale (made-up data): %d failures\n", g_failures);
        return 1;
    }
    printf("search and sale (made-up data): ok\n");
    return 0;
}
