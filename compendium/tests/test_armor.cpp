// The armor view's model (Armor.h) with made-up data: a cook-data.txt of a few pieces and a save written here.

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "Armor.h"
#include "CookData.h"
#include "Reserve.h"
#include "SaveFile.h"

using namespace Compendium;

namespace
{
    std::string Hex(const char* name)
    {
        char buf[16];
        snprintf(buf, sizeof(buf), "%08x", Crc32(name));
        return buf;
    }

    // ARMOR <hash> <actor> <next|-> <star> <buy> <create> <series> <n> <material> <count>...
    std::string Armor(const char* actor, const char* next, int star, const char* material = nullptr, int count = 0)
    {
        std::string line = "ARMOR " + Hex(actor) + " " + actor + " " + (next ? Hex(next) : std::string("-")) + " " +
                           std::to_string(star) + " 100 0 Test ";
        if (!material)
            return line + "0\n";
        return line + "1 " + Hex(material) + " " + std::to_string(count) + "\n";
    }

    std::string Label(const char* actor, const char* text)
    {
        return "LABEL " + Hex(actor) + " " + text + "\n";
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

    const ArmorPiece& Piece(const ArmorPlan& plan, const char* actor)
    {
        for (const ArmorPiece& p : plan.pieces)
            if (p.hash == Crc32(actor))
                return p;
        assert(!"no such piece");
        return plan.pieces[0];
    }
}

int main()
{
    // Pieces: a set of three (head up to star 2, body up to 1, legs with no upgrades), with a second look of the head;
    // one short of material, one never had, one had and not carried, one ready that shares the jelly, one that waits for
    // another fairy.
    std::string text = "BOTW_COMPENDIUM_DATA 1\n";
    text += Armor("Armor_001_Head", "Armor_101_Head", 1) + Armor("Armor_101_Head", "Armor_102_Head", 2, "Item_Jelly", 3) +
            Armor("Armor_102_Head", nullptr, 3, "Item_Jelly", 5) + Armor("Armor_001_Head_B", "Armor_101_Head", 1) +
            Armor("Armor_001_Upper", "Armor_101_Upper", 1) + Armor("Armor_101_Upper", nullptr, 2, "Item_Jelly", 3) +
            Armor("Armor_001_Lower", nullptr, 1) + Armor("Armor_002_Head", "Armor_103_Head", 1) +
            Armor("Armor_103_Head", nullptr, 2, "Item_Opal", 2) + Armor("Armor_003_Head", nullptr, 1) +
            Armor("Armor_004_Head", nullptr, 1) + Armor("Armor_005_Head", "Armor_105_Head", 1) +
            Armor("Armor_105_Head", nullptr, 2, "Item_Jelly", 3) + Armor("Armor_006_Head", "Armor_106_Head", 1) +
            Armor("Armor_106_Head", "Armor_107_Head", 2, "Item_Opal", 1) + Armor("Armor_107_Head", nullptr, 4, "Item_Opal", 1);
    const char* labels[][2] = {{"Armor_001_Head", "Hood"}, {"Armor_101_Head", "Hood"}, {"Armor_102_Head", "Hood"},
                               {"Armor_001_Head_B", "Hood"}, {"Armor_001_Upper", "Tunic"}, {"Armor_101_Upper", "Tunic"},
                               {"Armor_001_Lower", "Trousers"}, {"Armor_002_Head", "Helm"}, {"Armor_103_Head", "Helm"},
                               {"Armor_003_Head", "Mask"}, {"Armor_004_Head", "Circlet"}, {"Armor_005_Head", "Cap"},
                               {"Armor_105_Head", "Cap"}, {"Armor_006_Head", "Crown"}, {"Armor_106_Head", "Crown"},
                               {"Armor_107_Head", "Crown"}};
    for (const auto& l : labels)
        text += Label(l[0], l[1]);
    text += "ARMORSRC " + Hex("Armor_003_Head") + " shop 2 10.5 20 -30 40.25 Isha \xC2\xB7 Gerudo Town\n";
    text += "ARMORSRC " + Hex("Armor_003_Head") + " amiibo 0 amiibo \xC2\xB7 8-bit Link\n";
    text += "ARMORFX " + Hex("Armor_001_Head") + " Stealth up\n";

    ReserveData data;
    char error[160] = {};
    if (!data.Load(text.data(), text.size(), error, sizeof(error)))
    {
        printf("ReserveData: %s\n", error);
        return 1;
    }
    ArmorData sources;
    if (!sources.Load(text.data(), text.size(), error, sizeof(error)))
    {
        printf("ArmorData: %s\n", error);
        return 1;
    }
    assert(sources.sources.size() == 2 && sources.effects.size() == 1);
    const ArmorSource& shop = sources.sources[0];
    assert(shop.kind == ArmorKind::Shop && shop.pointCount == 2 && shop.x[0] == 10.5f && shop.z[1] == 40.25f);
    assert(strcmp(shop.text, "Isha \xC2\xB7 Gerudo Town") == 0);
    assert(sources.sources[1].kind == ArmorKind::Amiibo && sources.sources[1].pointCount == 0);
    assert(strcmp(sources.Effect(Crc32("Armor_001_Head")), "Stealth up") == 0 && sources.Effect(1)[0] == '\0');
    // A cook-data.txt of before (no such lines) loads; a broken line does not
    ArmorData none;
    assert(none.Load("ACTOR x\n", 8, error, sizeof(error)) && none.sources.empty());
    const std::string bad = "ARMORSRC zz shop 1 2\n";
    assert(!none.Load(bad.data(), bad.size(), error, sizeof(error)));
    const std::string cut = "ARMORSRC " + Hex("Armor_003_Head") + " shop 2 1 2 3\n";
    assert(!none.Load(cut.data(), cut.size(), error, sizeof(error)));

    const std::vector<uint8_t> bytes = Save(
        {{"IsGet_Armor_001_Head", 1}, {"IsGet_Armor_004_Head", 1}, {"IsGet_Armor_106_Head", 1}},
        {{"Armor_001_Head", 0}, {"Armor_101_Upper", 0}, {"Armor_001_Lower", 0}, {"Armor_002_Head", 0}, {"Armor_005_Head", 0},
         {"Armor_106_Head", 0}, {"Item_Jelly", 5}, {"Item_Opal", 1}});
    SaveFile save;
    assert(save.Load(bytes.data(), bytes.size()));
    std::vector<PouchItem> pouch(PouchSize);
    const int pouchCount = save.ReadPouch(pouch.data(), PouchSize);
    assert(pouchCount == 8);

    ArmorPlan plan;
    PlanArmor(data, save, pouch.data(), pouchCount, 2, plan);
    assert(plan.pieces.size() == 8); // the second look of the hood and every upgrade are not pieces
    assert(plan.pieces[0].hash == Crc32("Armor_001_Head") && plan.pieces[1].hash == Crc32("Armor_001_Upper") &&
           plan.pieces[2].hash == Crc32("Armor_001_Lower")); // a set together: head, body, legs
    const ArmorPiece& hood = Piece(plan, "Armor_001_Head");
    assert(hood.levelCount == 3 && hood.MaxStars() == 2 && hood.ever == 0 && hood.now == 0);
    assert(hood.state == ArmorState::UpgradeNow && hood.sharesMaterials);
    assert(Piece(plan, "Armor_005_Head").state == ArmorState::UpgradeNow && Piece(plan, "Armor_005_Head").sharesMaterials);
    assert(Piece(plan, "Armor_001_Upper").state == ArmorState::Complete && Piece(plan, "Armor_001_Upper").ever == 1);
    assert(Piece(plan, "Armor_001_Lower").state == ArmorState::Complete && Piece(plan, "Armor_001_Lower").MaxStars() == 0);
    assert(Piece(plan, "Armor_002_Head").state == ArmorState::Short && !Piece(plan, "Armor_002_Head").sharesMaterials);
    assert(Piece(plan, "Armor_003_Head").state == ArmorState::Missing && Piece(plan, "Armor_003_Head").ever == -1);
    assert(Piece(plan, "Armor_004_Head").state == ArmorState::NotCarried && Piece(plan, "Armor_004_Head").ever == 0);
    // In the pouch at star 1, star 3 next: three fairies needed, two restored
    assert(Piece(plan, "Armor_006_Head").state == ArmorState::NeedsFairy && Piece(plan, "Armor_006_Head").now == 1);
    // 5 jelly: the hood and the cap need 3 each, so only one of them now
    assert(plan.ready == 2 && plan.readyAtOnce == 1);
    assert(plan.had == 7 && plan.stars == 2 && plan.maxStars == 7);

    // With a third fairy the crown waits no more (it is short of nothing: the opal is enough for it alone)
    PlanArmor(data, save, pouch.data(), pouchCount, 3, plan);
    assert(Piece(plan, "Armor_006_Head").state == ArmorState::UpgradeNow && plan.ready == 3);

    // The two Snow Boots (0.2.12): Armor_140_Lower with no upgrades (lent during a quest) and Armor_141_Lower with its
    // levels, one name. One piece, named by the first (its ARMORSRC lines), with the levels of the second; either is
    // the first level, but only the second goes up (the next level is made from it).
    {
        static ReserveData boots;
        std::string bootsText = "BOTW_COMPENDIUM_DATA 1\n" + Armor("Armor_140_Lower", nullptr, 1) +
                                Armor("Armor_141_Lower", "Armor_156_Lower", 1);
        bootsText += "ARMOR " + Hex("Armor_156_Lower") + " Armor_156_Lower " + Hex("Armor_157_Lower") + " 2 100 0 Test 2 " +
                     Hex("Armor_141_Lower") + " 1 " + Hex("Item_Jelly") + " 3\n";
        bootsText += "ARMOR " + Hex("Armor_157_Lower") + " Armor_157_Lower - 3 100 0 Test 2 " + Hex("Armor_156_Lower") +
                     " 1 " + Hex("Item_Jelly") + " 5\n";
        for (const char* actor : {"Armor_140_Lower", "Armor_141_Lower", "Armor_156_Lower", "Armor_157_Lower"})
            bootsText += Label(actor, "Snow Boots");
        assert(boots.Load(bootsText.data(), bootsText.size(), error, sizeof(error)));
        const auto planFor = [&](const std::vector<std::pair<std::string, uint32_t>>& flags,
                              const std::vector<std::pair<std::string, int32_t>>& items, ArmorPlan& out) {
            const std::vector<uint8_t> b = Save(flags, items);
            SaveFile s;
            assert(s.Load(b.data(), b.size()));
            std::vector<PouchItem> p(PouchSize);
            const int n = s.ReadPouch(p.data(), PouchSize);
            PlanArmor(boots, s, p.data(), n, 4, out);
        };
        ArmorPlan none, lent, returned, own;
        planFor({}, {{"Item_Jelly", 9}}, none);
        assert(none.pieces.size() == 1 && none.maxStars == 2);
        const ArmorPiece& b = none.pieces[0];
        assert(b.hash == Crc32("Armor_140_Lower") && b.levelCount == 3 && b.levels[0]->hash == Crc32("Armor_141_Lower") &&
               b.firstToo && b.firstToo->hash == Crc32("Armor_140_Lower") && b.state == ArmorState::Missing);
        // Lent: in the pouch, the first level, but short of the boots the next level is made from
        planFor({{"IsGet_Armor_140_Lower", 1}}, {{"Armor_140_Lower", 0}, {"Item_Jelly", 9}}, lent);
        assert(lent.pieces[0].now == 0 && lent.pieces[0].ever == 0 && lent.pieces[0].state == ArmorState::Short &&
               lent.had == 1 && lent.ready == 0);
        // Taken back at the quest's end: had, not carried
        planFor({{"IsGet_Armor_140_Lower", 1}}, {{"Item_Jelly", 9}}, returned);
        assert(returned.pieces[0].now == -1 && returned.pieces[0].ever == 0 &&
               returned.pieces[0].state == ArmorState::NotCarried);
        // The ones that go up: ready, then one star up
        planFor({{"IsGet_Armor_140_Lower", 1}, {"IsGet_Armor_141_Lower", 1}}, {{"Armor_141_Lower", 0}, {"Item_Jelly", 9}}, own);
        assert(own.pieces[0].now == 0 && own.pieces[0].state == ArmorState::UpgradeNow && own.ready == 1);
        planFor({{"IsGet_Armor_156_Lower", 1}}, {{"Armor_156_Lower", 0}, {"Item_Jelly", 9}}, own);
        assert(own.pieces[0].now == 1 && own.stars == 1 && own.pieces[0].state == ArmorState::UpgradeNow);
    }

    // The END line of cook-data.txt (0.2.12): the lines before it. CookData and ReserveData refuse a file whose count
    // does not match ("cut") and read one without it (made before).
    const int lines = static_cast<int>(std::count(text.begin(), text.end(), '\n'));
    const std::string ended = text + "END " + std::to_string(lines) + "\n";
    assert(data.Load(ended.data(), ended.size(), error, sizeof(error)) && data.armorCount == 16);
    const std::string lost = text + "END " + std::to_string(lines + 1) + "\n";
    error[0] = '\0';
    assert(!data.Load(lost.data(), lost.size(), error, sizeof(error)) && strncmp(error, "cut: ", 5) == 0);
    static CookData cook;
    const std::string cookText = "BOTW_COMPENDIUM_DATA 1\n"
                                 "SYS 00000001 00000002 00000003 3f800000 3f800000 4 1 300 3f800000 3f800000 3f800000 "
                                 "3f800000 3f800000 0 5 10 15 20\n"
                                 "ACTOR 0000000a Item_Fruit_A 3 - 4 - -1 - - - - - 0\n"
                                 "RECIPE 0000000b - - 1 1 0000000a 0\n";
    assert(cook.Load(cookText.data(), cookText.size(), error, sizeof(error)) &&
           cook.fileEnd.status == DataFileEnd::Status::NoEnd);
    const std::string cookEnded = cookText + "END 4\r\n";
    assert(cook.Load(cookEnded.data(), cookEnded.size(), error, sizeof(error)) &&
           cook.fileEnd.status == DataFileEnd::Status::Complete && cook.actorCount == 1 && cook.recipeCount == 1);
    const std::string cookCut = cookText.substr(0, cookText.find("ACTOR")) + "RECIPE 0000000b - - 1 1 0000000a 0\nEND 4\n";
    assert(!cook.Load(cookCut.data(), cookCut.size(), error, sizeof(error)) &&
           strcmp(error, "cut: END says 4 lines, 3 before it") == 0);
    printf("armor: ok\n");
    return 0;
}
