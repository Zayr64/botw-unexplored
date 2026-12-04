#include "Armor.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "TextLine.h"

namespace Compendium
{
    namespace
    {
        ArmorKind KindOf(const char* word)
        {
            static const char* names[] = {"shop", "oven", "chest", "shrine", "quest", "amiibo", "dlc"};
            for (int i = 0; i < 7; i++)
                if (strcmp(word, names[i]) == 0)
                    return static_cast<ArmorKind>(i);
            return ArmorKind::Other;
        }

        bool EndsWith(const char* s, const char* end)
        {
            const size_t n = strlen(s), m = strlen(end);
            return n >= m && strcmp(s + n - m, end) == 0;
        }

        int SlotOf(const char* actor)
        {
            return strstr(actor, "_Upper") ? 1 : strstr(actor, "_Lower") ? 2 : 0;
        }

        // A position written in decimal ("-3800.3"; TextLine::Float reads the hex of a float's bits).
        bool Decimal(TextLine& line, float& out)
        {
            char word[24];
            if (!line.Word(word, sizeof(word)))
                return false;
            char* end = nullptr;
            out = strtof(word, &end);
            return end != word && *end == '\0';
        }

        bool IsMaterialSlot(const char* name)
        {
            return strncmp(name, "Armor_", 6) != 0 && strncmp(name, "Weapon_", 7) != 0 && strncmp(name, "Item_Cook_", 10) != 0;
        }
    }

    bool ArmorData::Load(const char* text, size_t size, char* error, size_t errorSize)
    {
        sources.clear();
        effects.clear();
        bool ok = true;
        ForEachLine(text, size, [&](const char* kind, TextLine& line, int lineNumber) {
            if (strcmp(kind, "ARMORSRC") == 0)
            {
                ArmorSource s;
                char word[16];
                int32_t count = 0;
                ok = line.Hex(s.piece) && line.Word(word, sizeof(word)) && line.Int(count) && count >= 0;
                s.kind = KindOf(word);
                for (int i = 0; ok && i < count; i++)
                {
                    float x = 0.0f, z = 0.0f;
                    ok = Decimal(line, x) && Decimal(line, z);
                    if (ok && s.pointCount < MaxSourcePoints)
                    {
                        s.x[s.pointCount] = x;
                        s.z[s.pointCount] = z;
                        s.pointCount++;
                    }
                }
                if (ok)
                {
                    line.Rest(s.text, sizeof(s.text));
                    ok = s.text[0] != '\0';
                }
                if (ok)
                    sources.push_back(s);
            }
            else if (strcmp(kind, "ARMORFX") == 0)
            {
                ArmorEffect e;
                ok = line.Hex(e.piece);
                if (ok)
                {
                    line.Rest(e.text, sizeof(e.text));
                    effects.push_back(e);
                }
            }
            if (!ok)
                snprintf(error, errorSize, "line %d: bad %s line", lineNumber, kind);
            return ok;
        });
        return ok;
    }

    const char* ArmorData::Effect(uint32_t piece) const
    {
        for (const ArmorEffect& e : effects)
            if (e.piece == piece)
                return e.text;
        return "";
    }

    void PlanArmor(const ReserveData& data, const SaveFile& save, const PouchItem* pouch, int pouchCount, int fairies,
                   ArmorPlan& out)
    {
        out = ArmorPlan();
        // The materials in the pouch (as the Reserve counts them)
        std::map<uint32_t, int32_t> have;
        for (int i = 0; i < pouchCount; i++)
            if (IsMaterialSlot(pouch[i].name))
                have[pouch[i].hash] += pouch[i].value;

        // The pieces: the lowest levels, by actor name, one per English name
        std::vector<uint32_t> upgraded;
        std::vector<const ArmorEntry*> all;
        for (int i = 0; i < data.armorCount; i++)
        {
            all.push_back(&data.armors[i]);
            if (data.armors[i].next)
                upgraded.push_back(data.armors[i].next);
        }
        std::sort(upgraded.begin(), upgraded.end());
        std::sort(all.begin(), all.end(), [](const ArmorEntry* a, const ArmorEntry* b) { return strcmp(a->name, b->name) < 0; });
        // Two lowest levels can share a name: the Snow Boots are Armor_140_Lower, with no upgrades (lent during a quest,
        // taken back at its end), and Armor_141_Lower, with four (until 0.2.12 only the first was known). They are one
        // piece: named by the first (as armor_sources.py names its sources), with the levels of the longest chain, and
        // either counts for the first level.
        std::vector<std::string> names;
        std::vector<std::vector<const ArmorEntry*>> bases;
        for (const ArmorEntry* a : all)
        {
            const char* label = data.Label(a->hash);
            if (!label[0] || EndsWith(a->name, "_B") || std::binary_search(upgraded.begin(), upgraded.end(), a->hash))
                continue;
            const auto known = std::find(names.begin(), names.end(), label);
            if (known != names.end())
            {
                bases[known - names.begin()].push_back(a);
                continue;
            }
            names.push_back(label);
            bases.push_back({a});
        }
        const auto chainLength = [&](const ArmorEntry* a) {
            int n = 0;
            for (const ArmorEntry* e = a; e && n < MaxArmorLevels; e = e->next ? data.FindArmor(e->next) : nullptr)
                n++;
            return n;
        };
        const auto inPouch = [&](const ArmorEntry* a) {
            for (int i = 0; i < pouchCount; i++)
                if (pouch[i].hash == a->hash)
                    return true;
            return false;
        };
        for (const std::vector<const ArmorEntry*>& group : bases)
        {
            const ArmorEntry* a = group[0];
            for (const ArmorEntry* other : group)
                if (chainLength(other) > chainLength(a))
                    a = other;
            ArmorPiece p;
            p.hash = group[0]->hash;
            p.slot = SlotOf(a->name);
            for (const ArmorEntry* other : group)
                if (other != a && !p.firstToo)
                    p.firstToo = other;
            for (const ArmorEntry* e = a; e && p.levelCount < MaxArmorLevels; e = e->next ? data.FindArmor(e->next) : nullptr)
                p.levels[p.levelCount++] = e;
            for (int level = 0; level < p.levelCount; level++)
            {
                char flag[80];
                snprintf(flag, sizeof(flag), "IsGet_%s", p.levels[level]->name);
                bool got = false;
                if (save.GetBool(flag, got) && got)
                    p.ever = level;
                if (inPouch(p.levels[level]))
                    p.now = std::max(p.now, level);
            }
            // Only the other first level in the pouch: the piece is there, but the next level is made from this one
            bool onlyFirstToo = false;
            if (p.firstToo)
            {
                char flag[80];
                snprintf(flag, sizeof(flag), "IsGet_%s", p.firstToo->name);
                bool got = false;
                if (save.GetBool(flag, got) && got)
                    p.ever = std::max(p.ever, 0);
                onlyFirstToo = p.now < 0 && inPouch(p.firstToo);
                if (onlyFirstToo)
                    p.now = 0;
            }
            p.ever = std::max(p.ever, p.now);
            if (p.now < 0)
                p.state = p.ever >= 0 ? ArmorState::NotCarried : ArmorState::Missing;
            else if (p.now == p.MaxStars())
                p.state = ArmorState::Complete;
            else
            {
                const ArmorEntry& next = *p.levels[p.now + 1];
                p.state = next.star - 1 > fairies ? ArmorState::NeedsFairy
                          : onlyFirstToo         ? ArmorState::Short
                                                 : ArmorState::UpgradeNow;
                for (int k = 0; k < next.ingredientCount && p.state == ArmorState::UpgradeNow; k++)
                    if (!data.FindArmor(next.ingredients[k]) && have[next.ingredients[k]] < next.amounts[k])
                        p.state = ArmorState::Short;
            }
            out.pieces.push_back(p);
        }
        // A set's pieces together (Armor_NNN), head, body, legs
        std::stable_sort(out.pieces.begin(), out.pieces.end(), [](const ArmorPiece& a, const ArmorPiece& b) {
            const int set = strncmp(a.levels[0]->name, b.levels[0]->name, 9);
            return set != 0 ? set < 0 : a.slot < b.slot;
        });

        // The ready ones: how many the pouch covers at once (the cheapest first), and which share a material that is not
        // enough for all of them.
        std::vector<ArmorPiece*> ready;
        std::map<uint32_t, int32_t> wanted;
        for (ArmorPiece& p : out.pieces)
        {
            out.had += p.ever >= 0;
            out.stars += std::max(0, p.ever);
            out.maxStars += p.MaxStars();
            if (p.state != ArmorState::UpgradeNow)
                continue;
            ready.push_back(&p);
            const ArmorEntry& next = *p.levels[p.now + 1];
            for (int k = 0; k < next.ingredientCount; k++)
                if (!data.FindArmor(next.ingredients[k]))
                    wanted[next.ingredients[k]] += next.amounts[k];
        }
        out.ready = static_cast<int>(ready.size());
        auto cost = [&](const ArmorPiece* p) {
            const ArmorEntry& next = *p->levels[p->now + 1];
            int32_t n = 0;
            for (int k = 0; k < next.ingredientCount; k++)
                n += data.FindArmor(next.ingredients[k]) ? 0 : next.amounts[k];
            return n;
        };
        std::vector<ArmorPiece*> cheapest = ready;
        std::stable_sort(cheapest.begin(), cheapest.end(), [&](const ArmorPiece* a, const ArmorPiece* b) { return cost(a) < cost(b); });
        std::map<uint32_t, int32_t> left = have;
        for (ArmorPiece* p : cheapest)
        {
            const ArmorEntry& next = *p->levels[p->now + 1];
            bool fits = true;
            for (int k = 0; k < next.ingredientCount; k++)
                if (!data.FindArmor(next.ingredients[k]) && left[next.ingredients[k]] < next.amounts[k])
                    fits = false;
            if (!fits)
                continue;
            for (int k = 0; k < next.ingredientCount; k++)
                if (!data.FindArmor(next.ingredients[k]))
                    left[next.ingredients[k]] -= next.amounts[k];
            out.readyAtOnce++;
        }
        for (ArmorPiece* p : ready)
        {
            const ArmorEntry& next = *p->levels[p->now + 1];
            for (int k = 0; k < next.ingredientCount; k++)
                if (!data.FindArmor(next.ingredients[k]) && wanted[next.ingredients[k]] > have[next.ingredients[k]])
                    p->sharesMaterials = true;
        }
    }
}
