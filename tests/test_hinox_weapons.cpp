#include <cassert>
#include <cstdio>
#include <cstring>

#include "BossTypes.h"
#include "HinoxWeapons.h"

namespace
{
    int IndexOf(const char* actor)
    {
        for (int i = 0; i < Data::HinoxWeaponTableCount; ++i)
            if (std::strcmp(Data::HinoxWeaponTable[i].actor, actor) == 0)
                return i;
        return -1;
    }
}

// The weapons of the 40 Hinoxes, and what they become as the weapon level rises (LevelSensor's numbers).
int main()
{
    using namespace Data;
    int hinoxes = 0;
    for (int i = 0; i < BossTypesCount; ++i)
        if (BossTypes[i].type <= BossType::StalnoxAllDay)
        {
            ++hinoxes;
            assert(FindHinoxNecklace(BossTypes[i].hash) != nullptr);
        }
    assert(hinoxes == HinoxNecklacesCount && HinoxNecklacesCount == 40);
    assert(FindHinoxNecklace(0) == nullptr);

    // Every weapon leads to a better one or stays: no loop, no index out of the table
    for (int i = 0; i < HinoxWeaponTableCount; ++i)
    {
        assert(HinoxWeaponTable[i].actor[0] != '\0' && HinoxWeaponTable[i].name[0] != '\0');
        int steps = 0;
        for (int weapon = i; HinoxWeaponTable[weapon].next >= 0; weapon = HinoxWeaponTable[weapon].next)
        {
            const HinoxWeapon& next = HinoxWeaponTable[static_cast<int>(HinoxWeaponTable[weapon].next)];
            assert(HinoxWeaponTable[weapon].next < HinoxWeaponTableCount);
            assert(next.next < 0 || next.until > HinoxWeaponTable[weapon].until);
            assert(++steps < 4);
        }
    }

    int weapons = 0, two = 0, fixed = 0, changed = 0;
    for (int i = 0; i < HinoxNecklacesCount; ++i)
    {
        const HinoxNecklace& necklace = HinoxNecklaces[i];
        assert(i == 0 || HinoxNecklaces[i - 1].hash < necklace.hash);
        assert(FindHinoxNecklace(necklace.hash) == &necklace);
        fixed += !necklace.scales;
        two += necklace.weapons[2] < 0;
        for (int place = 0; place < HinoxMostWeapons; ++place)
        {
            assert(necklace.weapons[place] >= 0 || place == 2);
            assert(necklace.weapons[place] < HinoxWeaponTableCount);
            assert(HinoxWeaponAt(necklace, place, 0.0f) == necklace.weapons[place]);
            weapons += necklace.weapons[place] >= 0;
            changed += HinoxWeaponAt(necklace, place, 60.24f) != necklace.weapons[place];
        }
    }
    assert(weapons == 115 && two == 5 && fixed == 1);
    assert(changed == 83); // the same count as the game's loop gives, in the generator's check

    // The Traveler's Sword at each level: the next one only above the number, as the game compares
    const int traveler = IndexOf("Weapon_Sword_001");
    const int soldier = IndexOf("Weapon_Sword_002");
    const int knight = IndexOf("Weapon_Sword_003");
    const int royal = IndexOf("Weapon_Sword_024");
    HinoxNecklace made = {1, {static_cast<int8_t>(traveler), -1, -1}, true};
    assert(HinoxWeaponAt(made, 0, 12.0f) == traveler && HinoxWeaponAt(made, 0, 12.01f) == soldier);
    assert(HinoxWeaponAt(made, 0, 23.0f) == soldier && HinoxWeaponAt(made, 0, 23.01f) == knight);
    assert(HinoxWeaponAt(made, 0, 33.0f) == knight && HinoxWeaponAt(made, 0, 33.01f) == royal);
    assert(HinoxWeaponAt(made, 0, 1000.0f) == royal && HinoxWeaponAt(made, 1, 1000.0f) == -1);
    made.scales = false;
    assert(HinoxWeaponAt(made, 0, 1000.0f) == traveler);
    assert(WeaponLevelPerPoint > 0.0119f && WeaponLevelPerPoint < 0.0121f);

    std::printf("hinox weapons: ok\n");
    return 0;
}
