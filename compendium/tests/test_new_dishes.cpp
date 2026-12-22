// The dishes never made (NewDishes), on made-up-cook-data.txt and a save made here; the expected values are worked out
// by hand from that file. With the real cook-data.txt and a real save, what must hold of any answer.
//
// Usage: test_new_dishes <made-up-cook-data.txt> [cook-data.txt game_data.sav]

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "Cook.h"
#include "CookData.h"
#include "NewDishes.h"
#include "SaveFile.h"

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

    std::string ReadAll(const char* path)
    {
        std::ifstream file(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    }

    bool LoadData(const char* path, CookData& data)
    {
        const std::string text = ReadAll(path);
        char error[200] = {};
        const bool ok = data.Load(text.data(), text.size(), error, sizeof(error));
        Check(ok, std::string(path) + ": " + error);
        return ok;
    }

    // A save with these flags only
    std::vector<uint8_t> Save(const std::vector<std::pair<std::string, uint32_t>>& flags)
    {
        std::vector<std::pair<uint32_t, uint32_t>> records;
        for (const auto& f : flags)
            records.push_back({Crc32(f.first.c_str()), f.second});
        for (uint32_t i = 0; records.size() < 40; i++)
            records.push_back({0x10000000u + i, 0});
        std::sort(records.begin(), records.end());
        std::vector<uint8_t> bytes(12, 0);
        for (const auto& r : records)
        {
            uint8_t b[8];
            memcpy(b, &r.first, 4);
            memcpy(b + 4, &r.second, 4);
            bytes.insert(bytes.end(), b, b + 8);
        }
        return bytes;
    }

    StockItem Item(const char* name, int32_t count)
    {
        StockItem s;
        s.hash = Crc32(name);
        s.count = count;
        return s;
    }

    std::string Describe(const CookData& data, const std::vector<FoundDish>& dishes)
    {
        std::string out;
        for (const FoundDish& d : dishes)
        {
            const Actor* dish = data.FindActor(d.result.actor);
            out += (out.empty() ? "" : "; ") + std::string(dish ? dish->name : "?") + " = ";
            for (int i = 0; i < d.itemCount; i++)
            {
                const Actor* a = data.FindActor(d.items[i]);
                out += (i ? "+" : "") + std::string(a ? a->name : "?");
            }
            out += " (" + std::to_string(d.cost) + ")";
        }
        return out;
    }

    // What must hold of any answer: never made, within the stock, no fairy, really gives the dish, the cheapest first
    void CheckAnswer(const CookData& data, const SaveFile& save, const std::vector<StockItem>& stock,
                     const std::vector<FoundDish>& dishes, const std::string& what)
    {
        int32_t last = 0;
        std::vector<uint32_t> seen;
        for (const FoundDish& d : dishes)
        {
            const std::string one = what + ": " + Describe(data, {d});
            Check(NeverMade(data, save, d.result.actor), one + " was made already");
            Check(std::find(seen.begin(), seen.end(), d.result.actor) == seen.end(), one + " comes twice");
            seen.push_back(d.result.actor);
            const CookResult again = Cook(data, d.items, d.itemCount);
            Check(again.actor == d.result.actor && !again.failure, one + " gives another dish");
            int32_t cost = 0;
            for (int i = 0; i < d.itemCount; i++)
            {
                int32_t have = 0;
                for (const StockItem& s : stock)
                    have += s.hash == d.items[i] ? s.count : 0;
                Check(std::count(d.items, d.items + d.itemCount, d.items[i]) <= have, one + " uses more than there is");
                Check(d.items[i] != Crc32("Animal_Insect_F"), one + " takes a fairy");
                cost += data.FindActor(d.items[i])->sellingPrice;
            }
            Check(cost == d.cost, one + " costs " + std::to_string(cost));
            Check(d.cost >= last, one + " is out of order");
            last = d.cost;
        }
    }

    void MadeUp(const char* path)
    {
        std::unique_ptr<CookData> data(new CookData());
        if (!LoadData(path, *data))
            return;
        const std::vector<StockItem> stock = {Item("Fruit_Red", 2),  Item("Fruit_Strong", 1), Item("Bug_Gold", 1),
                                              Item("Bug_Strong", 1), Item("Part_Fang", 1),    Item("Part_Horn", 1),
                                              Item("Animal_Insect_F", 3)};
        int evaluated = 0;

        // Nothing made: the dish of one fruit takes the cheaper one (3 against 5), the elixir the cheaper insect (6
        // against 10) and the cheaper part (7 against 15).
        std::vector<uint8_t> bytes = Save({{"IsGet_Dish_Plate", 0}, {"IsGet_Dish_Elixir", 0}, {"IsGet_Dish_Dubious", 0}});
        SaveFile none;
        Check(none.Load(bytes.data(), bytes.size()), "the save made here loads");
        std::vector<FoundDish> found = FindNewDishes(*data, none, stock.data(), static_cast<int>(stock.size()), evaluated);
        Check(Describe(*data, found) == "Dish_Plate = Fruit_Red (3); Dish_Elixir = Bug_Strong+Part_Horn (13)",
              "nothing made: " + Describe(*data, found));
        CheckAnswer(*data, none, stock, found, "nothing made");
        Check(evaluated > 0, "the pots cooked are counted");
        Check(!NeverMade(*data, none, Crc32("Dish_Dubious")), "the failure is never one to make");
        Check(!NeverMade(*data, none, Crc32("Dish_Rock")), "a dish without a flag is not marked");
        Check(!NeverMade(*data, none, 0x12345678u), "an unknown dish is not marked");
        const DishCount before = CountDishes(*data, none);

        // One made: only the other is left, and the count goes up by one
        std::vector<uint8_t> bytesOne = Save({{"IsGet_Dish_Plate", 1}, {"IsGet_Dish_Elixir", 0}});
        SaveFile one;
        Check(one.Load(bytesOne.data(), bytesOne.size()), "the second save loads");
        found = FindNewDishes(*data, one, stock.data(), static_cast<int>(stock.size()), evaluated);
        Check(Describe(*data, found) == "Dish_Elixir = Bug_Strong+Part_Horn (13)", "one made: " + Describe(*data, found));
        const DishCount after = CountDishes(*data, one);
        Check(after.all == before.all && after.made == before.made + 1, "the count goes up by one");

        // No part for the elixir, and nothing at all
        const std::vector<StockItem> bugs = {Item("Bug_Strong", 5), Item("Part_Horn", 0)};
        Check(FindNewDishes(*data, one, bugs.data(), static_cast<int>(bugs.size()), evaluated).empty(), "no part, no elixir");
        Check(FindNewDishes(*data, none, nullptr, 0, evaluated).empty(), "an empty pouch gives nothing");
    }

    void Real(const char* dataPath, const char* savePath)
    {
        std::unique_ptr<CookData> data(new CookData());
        if (!LoadData(dataPath, *data))
            return;
        const std::string file = ReadAll(savePath);
        SaveFile save;
        Check(save.Load(reinterpret_cast<const uint8_t*>(file.data()), file.size()), "the real save loads");

        const DishCount count = CountDishes(*data, save);
        Check(count.all == 116, "dishes there are: " + std::to_string(count.all));
        Check(count.made >= 0 && count.made <= count.all, "dishes made: " + std::to_string(count.made));

        std::vector<PouchItem> pouch(PouchSize);
        const int items = save.ReadPouch(pouch.data(), PouchSize);
        std::vector<StockItem> stock;
        for (int i = 0; i < items; i++)
            if (data->FindActor(pouch[i].hash))
                stock.push_back(Item(pouch[i].name, pouch[i].value));
        int evaluated = 0;
        const std::vector<FoundDish> now =
            FindNewDishes(*data, save, stock.data(), static_cast<int>(stock.size()), evaluated);
        CheckAnswer(*data, save, stock, now, "the pouch");
        Check(static_cast<int>(now.size()) <= count.all - count.made, "no more than are left");
        printf("new dishes: %d of %d made, %d more with the pouch (%d pots)\n", count.made, count.all,
               static_cast<int>(now.size()), evaluated);
    }
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        printf("usage: %s <made-up-cook-data.txt> [cook-data.txt game_data.sav]\n", argv[0]);
        return 2;
    }
    MadeUp(argv[1]);
    if (argc > 3)
        Real(argv[2], argv[3]);
    if (g_failures == 0)
        printf("new dishes: ok%s\n", argc > 3 ? ", with cook-data and a save" : "");
    return g_failures == 0 ? 0 : 1;
}
