#include <cassert>
#include <cstring>
#include <set>

#include "Chests.h"

namespace
{
    const Data::Chest* Find(const Data::Chest* chests, int count, uint32_t hash)
    {
        for (int i = 0; i < count; ++i)
            if (chests[i].hash == hash)
                return &chests[i];
        return nullptr;
    }

    const char* ItemOf(const Data::Chest& chest)
    {
        return Data::ChestItemNames[chest.item];
    }
}

int main()
{
    using Data::ChestContents;
    using Data::ChestGroup;

    // Every chest has its own flag, a kind of content and an item with a name.
    std::set<uint32_t> hashes;
    int masterModeOnly = 0, dlc = 0;
    // group: that of the table, or Count for the table of the ordinary chests
    const auto check = [&](const Data::Chest* chests, int count, ChestGroup group)
    {
        int inNormalMode = 0;
        for (int i = 0; i < count; ++i)
        {
            const Data::Chest& chest = chests[i];
            assert(chest.hash != 0 && hashes.insert(chest.hash).second);
            assert(i == 0 || chests[i - 1].hash < chest.hash);
            assert(chest.contents < static_cast<uint8_t>(ChestContents::Count));
            assert(chest.item < Data::ChestItemNamesCount && ItemOf(chest)[0] != 0);
            // Inside the map: about -5000..5000 by -4000..4000
            assert(chest.x > -5100.0f && chest.x < 5100.0f && chest.y > -4100.0f && chest.y < 4100.0f);
            masterModeOnly += (chest.flags & Data::ChestMasterModeOnly) != 0;
            dlc += (chest.flags & Data::ChestDlc) != 0;
            inNormalMode += (chest.flags & Data::ChestMasterModeOnly) == 0;

            const ChestContents contents = static_cast<ChestContents>(chest.contents);
            const bool kept = contents == ChestContents::Armor || contents == ChestContents::KeyItem ||
                              contents == ChestContents::HorseGear;
            const bool gear = contents == ChestContents::Weapon || contents == ChestContents::Bow ||
                              contents == ChestContents::Shield;
            if (group == ChestGroup::Count)
                // Armor, key items and horse gear are never in an ordinary chest.
                assert(!kept);
            else
            {
                // Each group has its kinds of content, and the kind tells the group; arrows, gems and rupees
                // are in none.
                assert(Data::GroupOf(chest.contents) == group);
                assert(group == ChestGroup::Armor ? kept
                       : (group == ChestGroup::Weapon ? gear : contents == ChestContents::Material));
            }
        }
        return inNormalMode;
    };
    assert(check(Data::Chests, Data::ChestsCount, ChestGroup::Count) == 1104);
    assert(check(Data::ArmorChests, Data::ArmorChestsCount, ChestGroup::Armor) == 36);
    assert(check(Data::WeaponChests, Data::WeaponChestsCount, ChestGroup::Weapon) == 44);
    assert(check(Data::MaterialChests, Data::MaterialChestsCount, ChestGroup::Material) == 10);
    assert(Data::ChestsCount + Data::ArmorChestsCount + Data::WeaponChestsCount + Data::MaterialChestsCount == 1312);
    assert(masterModeOnly == 118 && dlc == 24);

    // Each group has an image of its own.
    assert(std::strcmp(Data::IconOf(ChestGroup::Armor), "romfs:/chestarmor.png") == 0);
    assert(std::strcmp(Data::IconOf(ChestGroup::Weapon), "romfs:/chestweapon.png") == 0);
    assert(std::strcmp(Data::IconOf(ChestGroup::Material), "romfs:/chestmaterial.png") == 0);

    // Three chests by the name of their flag in the save (its CRC32).
    const Data::Chest* shield = Find(Data::WeaponChests, Data::WeaponChestsCount, 2175256561u); // MainField_TBox_Field_Iron_628080506
    assert(shield != nullptr && std::strcmp(ItemOf(*shield), "Hylian Shield") == 0 && shield->flags == 0);
    assert(static_cast<ChestContents>(shield->contents) == ChestContents::Shield);
    const Data::Chest* mask = Find(Data::ArmorChests, Data::ArmorChestsCount, 2124646826u);
    assert(mask != nullptr && std::strcmp(ItemOf(*mask), "Majora's Mask") == 0 && mask->flags == Data::ChestDlc);
    const Data::Chest* vest = Find(Data::ArmorChests, Data::ArmorChestsCount, 1013528320u);
    assert(vest != nullptr && std::strcmp(ItemOf(*vest), "Salvager Vest") == 0 && vest->flags == Data::ChestSideQuest);
    assert(Find(Data::Chests, Data::ChestsCount, 2175256561u) == nullptr);
    assert(Find(Data::ArmorChests, Data::ArmorChestsCount, 2175256561u) == nullptr);

    // zayr29: every item of the armor-group chests has the flags that tell it is had (IsGet_<actor>), sorted by item;
    // an armor piece has one per level of upgrade (the Warm Doublet has none: one flag)
    {
        std::set<int> withFlags;
        int previous = -1;
        for (int i = 0; i < Data::ChestItemOwnFlagsCount; ++i)
        {
            const Data::ChestItemOwnFlag& flag = Data::ChestItemOwnFlags[i];
            assert(flag.item < Data::ChestItemNamesCount && flag.hash != 0 && flag.item >= previous);
            previous = flag.item;
            withFlags.insert(flag.item);
        }
        for (int i = 0; i < Data::ArmorChestsCount; ++i)
            assert(withFlags.count(Data::ArmorChests[i].item) == 1);
        const auto flagsOf = [](const char* name)
        {
            int count = 0;
            for (int i = 0; i < Data::ChestItemOwnFlagsCount; ++i)
                count += std::strcmp(Data::ChestItemNames[Data::ChestItemOwnFlags[i].item], name) == 0;
            return count;
        };
        assert(flagsOf("Warm Doublet") == 1);           // IsGet_Armor_044_Upper
        assert(flagsOf("Tunic of the Wild") >= 4);      // its levels of upgrade
        assert(flagsOf("Travel Medallion") == 1);       // a key item
        assert(flagsOf("Royal Broadsword") == 0);       // a weapon: not in the armor group
    }

    // zayr39: the notes are of special chests that the map can show in Normal Mode, sorted. Those made by a flag, and
    // only those, have it; those of the side quest are in it.
    {
        using Data::ChestHow;
        const auto special = [](uint32_t hash) -> const Data::Chest*
        {
            if (const Data::Chest* armor = Find(Data::ArmorChests, Data::ArmorChestsCount, hash))
                return armor;
            if (const Data::Chest* weapon = Find(Data::WeaponChests, Data::WeaponChestsCount, hash))
                return weapon;
            return Find(Data::MaterialChests, Data::MaterialChestsCount, hash);
        };
        int count[static_cast<int>(ChestHow::Count)] = {};
        for (int i = 0; i < Data::ChestNotesCount; ++i)
        {
            const Data::ChestNote& note = Data::ChestNotes[i];
            assert(i == 0 || Data::ChestNotes[i - 1].hash < note.hash);
            const Data::Chest* chest = special(note.hash);
            assert(chest != nullptr && !(chest->flags & (Data::ChestMasterModeOnly | Data::ChestEnemyCamp)));
            assert(Data::FindChestNote(note.hash) == &note);
            assert(note.how < ChestHow::Count && (note.how <= ChestHow::Collaboration) == (note.flag != 0));
            assert((note.how == ChestHow::Collaboration) == ((chest->flags & Data::ChestSideQuest) != 0));
            ++count[static_cast<int>(note.how)];
        }
        const int expected[] = {3, 1, 1, 1, 1, 2, 3, 1, 2, 20};
        for (int i = 0; i < static_cast<int>(ChestHow::Count); ++i)
            assert(count[i] == expected[i]);
        const auto howOf = [](uint32_t hash) { return Data::FindChestNote(hash)->how; };
        assert(howOf(2175256561u) == ChestHow::Stalnox); // the Hylian Shield
        assert(howOf(308358406u) == ChestHow::Shrines);  // the Tunic of the Wild
        assert(howOf(361307386u) == ChestHow::Ruta);     // the Lightscale Trident
        assert(Data::FindChestNote(1722609091u) == nullptr); // made by the DLC being there
        assert(Data::FindChestNote(459770655u) == nullptr);  // the one of the start of the game
        assert(Data::FindChestNote(0u) == nullptr);
    }
    // Each item has the actor of its chests, for its picture on the chest's card (0.2.3)
    assert(Data::ChestItemActorsCount == Data::ChestItemNamesCount);
    for (int i = 0; i < Data::ChestItemActorsCount; i++)
        assert(Data::ChestItemActors[i][0] != '\0');
    return 0;
}
