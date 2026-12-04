// The Reserve (PlanReserve) on the made-up cook-data.txt of test_search_sale (made-up-cook-data.txt, in this folder)
// and a save written here, so it runs without the game's files. Every expected value is worked out by hand from that
// file; the comments show the sums.
//
// Usage: test_reserve <made-up-cook-data.txt>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "CookData.h"
#include "Reserve.h"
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

    uint32_t H(const char* name)
    {
        return Crc32(name);
    }

    // A save: the flags, then the pouch (64-byte names, 4 characters a record, and their counts), sorted by hash.
    std::vector<uint8_t> Save(const std::vector<std::pair<std::string, uint32_t>>& flags,
                              const std::vector<std::pair<std::string, int32_t>>& pouch)
    {
        std::vector<std::pair<uint32_t, uint32_t>> records;
        for (const auto& f : flags)
            records.push_back({Crc32(f.first.c_str()), f.second});
        for (const auto& item : pouch)
        {
            char name[64] = {};
            strncpy(name, item.first.c_str(), sizeof(name) - 1);
            for (int k = 0; k < 16; k++)
            {
                uint32_t v = 0;
                memcpy(&v, name + k * 4, 4);
                records.push_back({Crc32("PorchItem"), v});
            }
        }
        for (const auto& item : pouch)
            records.push_back({Crc32("PorchItem_Value1"), static_cast<uint32_t>(item.second)});
        for (uint32_t i = 0; records.size() < 40; i++)
            records.push_back({0x10000000u + i, 0});
        std::stable_sort(records.begin(), records.end(),
                         [](const std::pair<uint32_t, uint32_t>& a, const std::pair<uint32_t, uint32_t>& b) { return a.first < b.first; });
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

    // The plan of a save with this pouch and these flags.
    void Plan(const CookData& cook, const ReserveData& data, const std::vector<std::pair<std::string, uint32_t>>& flags,
              ReservePlan& out)
    {
        const std::vector<uint8_t> bytes =
            Save(flags, {{"Armor_Hood_1", 0}, {"Armor_Belt_2", 0}, {"Fruit_Red", 10}, {"Part_Horn", 1}, {"Herb_Big", 2},
                         {"Stone_Blue", 5}, {"Item_Cook_Plate", 1}, {"Weapon_Sword", 1}});
        SaveFile save;
        Check(save.Load(bytes.data(), bytes.size()), "the made-up save loads");
        std::vector<PouchItem> pouch(PouchSize);
        const int pouchCount = save.ReadPouch(pouch.data(), PouchSize);
        Check(pouchCount == 8, "8 pouch items: " + std::to_string(pouchCount));
        PlanReserve(cook, data, save, pouch.data(), pouchCount, out);
    }

    std::string Needs(const MaterialPlan* m)
    {
        if (!m)
            return "not in the plan";
        std::string out = "have " + std::to_string(m->have) + ", need";
        for (int t = 0; t < TierCount; t++)
            out += " " + std::to_string(m->need[t]);
        return out;
    }

    // `need`: by tier (OwnedReachable, OwnedNextFairy, ArmorNotOwned, Crafted, Quests).
    void Material(const ReservePlan& plan, const char* item, int32_t have, std::vector<int32_t> need, bool ever)
    {
        const MaterialPlan* m = plan.Find(H(item));
        bool ok = m && m->have == have && m->everObtained == ever;
        for (int t = 0; ok && t < TierCount; t++)
            ok = m->need[t] == need[t];
        Check(ok, std::string(item) + ": " + Needs(m));
    }

    const MaterialUse* Use(const ReservePlan& plan, Tier tier, uint32_t what, const char* item)
    {
        for (int i = 0; i < plan.useCount; i++)
            if (plan.uses[i].tier == tier && plan.uses[i].what == what && plan.uses[i].item == H(item))
                return &plan.uses[i];
        return nullptr;
    }

    void Data(const ReserveData& data)
    {
        Check(data.armorCount == 13 && data.craftCount == 3 && data.shopItemCount == 3 && data.questCount == 3 &&
                  data.labelCount == 10,
              "13 armors, 3 crafts, 3 shop items, 3 quest needs, 10 labels");
        const ArmorEntry* hood = data.FindArmor(H("Armor_Hood_3"));
        Check(hood && hood->star == 3 && hood->next == 0 && hood->ingredientCount == 3 &&
                  hood->ingredients[0] == H("Armor_Hood_2") && hood->amounts[1] == 2,
              "Hood 3 read");
        Check(data.FindArmor(H("Armor_Cap_1")) && data.FindArmor(H("Armor_Cap_1"))->amiibo &&
                  !data.FindArmor(H("Armor_Hood_1"))->amiibo,
              "the Amiibo_ series is amiibo");
        Check(data.FindShopItem(H("Armor_Mask_1")) && data.FindShopItem(H("Armor_Mask_1"))->crafted &&
                  !data.FindShopItem(H("Armor_Belt_1"))->crafted && !data.FindShopItem(H("Armor_Hood_1")),
              "the shop: the mask made, the belt bought, the hood in neither");
        const QuestNeed& unknown = data.quests[1];
        Check(unknown.item == H("Herb_Big") && !unknown.countKnown && unknown.count == 1 &&
                  strcmp(unknown.title, "Fruit for the cook") == 0,
              "a quest with no number counts 1");
        Check(strcmp(data.Label(H("Armor_Coat_1")), "Coat") == 0 && data.Label(H("Fruit_Red"))[0] == '\0',
              "labels");
    }

    // One fairy restored, 500 rupees. The pouch: Hood 1 and Belt 2 (armor), Red Fruit 10, Horn 1, Big Herb 2, Blue
    // Stone 5, a dish and a weapon (neither a material).
    void OneFairy(const CookData& cook, const ReserveData& data, ReservePlan& plan)
    {
        Plan(cook, data,
             {{"CurrentRupee", 500}, {"RevivalGreatFairy1", 1}, {"RevivalGreatFairy2", 0}, {"RevivalGreatFairy3", 0},
              {"RevivalGreatFairy4", 0}, {"AmountRupeeForRevivalFountain2", 100},
              {"AmountRupeeForRevivalFountain3", 500}, {"AmountRupeeForRevivalFountain4", 1000},
              {"IsGet_Weapon_Bow_1", 1}, {"Quest_Gem_Done", 1}, {"IsGet_Part_Fang", 1}},
             plan);
        Check(plan.fairies == 1 && plan.rupees == 500, "one fairy, 500 rupees");
        // Hood 2 takes one star (one fairy: now); Hood 3 and Belt 3 take two (the next fairy)
        Check(plan.ownedArmorPieces == 2 && plan.ownedUpgradesLeft[0] == 1 && plan.ownedUpgradesLeft[1] == 2,
              "owned: 2 pieces, 1 upgrade now and 2 after the next fairy");
        // Not owned: the coat (bought, 300) and the mask (made, 50). Belt 1 is below the Belt 2 in the pouch; the boots
        // have no shop and no upgrade; Hood 1 B is the hood's other look; the cap is amiibo.
        Check(plan.notOwnedPieces == 2 && plan.notOwnedForSale == 2, "not owned: the coat and the mask");
        // The blade, not the bow (obtained) nor the arrows (not a weapon). One quest open, one with no number.
        Check(plan.craftedItems == 1 && plan.pendingQuests == 1 && plan.questsWithUnknownCount == 1,
              "the blade to make, one quest open");
        // The fountains still closed: 100 + 500 + 1000
        const int32_t rupees[TierCount] = {0, 1600, 350, 100, 0};
        bool sameRupees = true;
        for (int t = 0; t < TierCount; t++)
            sameRupees = sameRupees && plan.rupeesNeeded[t] == rupees[t];
        Check(sameRupees && plan.RupeesNeeded(AllTiers) == 2050 && plan.RupeesNeeded(3) == 1600,
              "rupees: " + std::to_string(plan.RupeesNeeded(AllTiers)));

        // Red Fruit: Hood 2 (3, now), Hood 3 (2, next fairy), the quest (5)
        Material(plan, "Fruit_Red", 10, {3, 2, 0, 0, 5}, true);
        Material(plan, "Part_Horn", 1, {0, 2, 0, 0, 0}, true);
        // Big Herb: Coat 2 (4) and the quest with no number (1)
        Material(plan, "Herb_Big", 2, {0, 0, 4, 0, 1}, true);
        // Blue Stone: the mask (2) and the blade (1)
        Material(plan, "Stone_Blue", 5, {0, 0, 2, 1, 0}, true);
        // Not in the pouch: the Quiet Herb never had, the Fang had once (its IsGet_ flag)
        Material(plan, "Herb_Quiet", 0, {0, 2, 0, 0, 0}, false);
        Material(plan, "Part_Fang", 0, {0, 0, 0, 2, 0}, true);
        Check(plan.materialCount == 6, "6 materials: " + std::to_string(plan.materialCount));

        const MaterialPlan* red = plan.Find(H("Fruit_Red"));
        const MaterialPlan* stone = plan.Find(H("Stone_Blue"));
        const MaterialPlan* herb = plan.Find(H("Herb_Big"));
        Check(red && red->Needed(AllTiers) == 10 && red->Free(AllTiers) == 0 && red->Free(3) == 5,
              "Red Fruit: none free, 5 with only the owned armor");
        Check(stone && stone->Free(AllTiers) == 2 && stone->Free(3) == 5, "Blue Stone: 2 free, 5 with the owned armor");
        Check(herb && herb->Free(AllTiers) == 0 && herb->Free(3) == 2 && plan.Find(H("Part_Horn"))->Free(AllTiers) == 0,
              "Big Herb and Horn: none free (they are short)");

        // What each one is for: the hood's two steps take Red Fruit together (stars 1 to 2)
        Check(plan.useCount == 9, "9 uses: " + std::to_string(plan.useCount));
        const MaterialUse* u = Use(plan, OwnedReachable, H("Armor_Hood_1"), "Fruit_Red");
        Check(u && u->amount == 5 && u->fromStar == 1 && u->toStar == 2, "the hood's Red Fruit, stars 1 to 2");
        u = Use(plan, OwnedReachable, H("Armor_Belt_2"), "Herb_Quiet");
        Check(u && u->amount == 2 && u->fromStar == 2 && u->toStar == 2, "the belt's Quiet Herb, star 2");
        u = Use(plan, ArmorNotOwned, H("Armor_Mask_1"), "Stone_Blue");
        Check(u && u->amount == 2 && u->fromStar == 0, "the mask's stones, to make it");
        u = Use(plan, ArmorNotOwned, H("Armor_Coat_1"), "Herb_Big");
        Check(u && u->amount == 4 && u->fromStar == 1, "the coat's herbs, star 1");
        u = Use(plan, Crafted, H("Weapon_Blade_1"), "Part_Fang");
        Check(u && u->amount == 2, "the blade's fangs");
        u = Use(plan, Quests, 0, "Fruit_Red");
        const MaterialUse* unknown = Use(plan, Quests, 1, "Herb_Big");
        Check(u && u->amount == 5 && unknown && unknown->amount == 1 && !Use(plan, Quests, 2, "Stone_Blue"),
              "the quest open, not the one finished");
    }

    // Two fairies: every owned upgrade is within reach; both weapons made and the fruit quest finished.
    void TwoFairies(const CookData& cook, const ReserveData& data, ReservePlan& plan)
    {
        Plan(cook, data,
             {{"CurrentRupee", 500}, {"RevivalGreatFairy1", 1}, {"RevivalGreatFairy2", 1},
              {"AmountRupeeForRevivalFountain3", 500}, {"AmountRupeeForRevivalFountain4", 1000},
              {"IsGet_Weapon_Blade_1", 1}, {"IsGet_Weapon_Bow_1", 1}, {"Quest_Fruit_Done", 1}},
             plan);
        Check(plan.fairies == 2 && plan.ownedUpgradesLeft[0] == 3 && plan.ownedUpgradesLeft[1] == 0,
              "two fairies: 3 upgrades now");
        Check(plan.rupeesNeeded[OwnedNextFairy] == 1500 && plan.rupeesNeeded[Crafted] == 0 && plan.craftedItems == 0 &&
                  plan.pendingQuests == 1 && plan.questsWithUnknownCount == 0,
              "1500 rupees for the fountains; nothing to make; the gem quest open");
        Material(plan, "Fruit_Red", 10, {5, 0, 0, 0, 0}, true);
        Material(plan, "Part_Horn", 1, {2, 0, 0, 0, 0}, true);
        Material(plan, "Stone_Blue", 5, {0, 0, 2, 0, 1}, true);
        Check(!plan.Find(H("Part_Fang")), "no fang needed");
    }
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        printf("usage: test_reserve <made-up-cook-data.txt>\n");
        return 1;
    }
    std::ifstream in(argv[1], std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::unique_ptr<CookData> cook(new CookData());
    std::unique_ptr<ReserveData> data(new ReserveData());
    char error[128] = {};
    if (text.empty() || !cook->Load(text.data(), text.size(), error, sizeof(error)) ||
        !data->Load(text.data(), text.size(), error, sizeof(error)))
    {
        printf("FAIL: %s: %s\n", argv[1], text.empty() ? "not found" : error);
        return 1;
    }
    std::unique_ptr<ReservePlan> plan(new ReservePlan());
    Data(*data);
    OneFairy(*cook, *data, *plan);
    TwoFairies(*cook, *data, *plan);
    if (g_failures)
    {
        printf("reserve (made-up data): %d failures\n", g_failures);
        return 1;
    }
    printf("reserve (made-up data): ok\n");
    return 0;
}
