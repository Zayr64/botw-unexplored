// BotW Compendium: the best dishes from what is in the pouch, what to hold back for armor and quests, and what to
// sell.
//
// Four tabs (L/R): Dishes, Reserve, Sell, EXP. Everything is computed once from the save; X and Y change what counts
// as free (or what the sale may use) and compute again. Nothing is ever written to the game's save.

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include <switch.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat4x4.hpp>

#include "Graphics/Font.h"
#ifndef BOTW_COMPANION
#include "Graphics/InitGL.h"
#endif
#include "Graphics/ShapeBatch.h"
#include "Log.h"
#include "Measure.h"
#include "SwitchStyle.h"

#include "Cook.h"
#include "NewDishes.h"
#ifdef BOTW_COMPANION
#include "../../source/MiniBosses.h"
#include "../../source/SavefileIO.h"
#ifdef COMPANION_LOG_CARDS
#include "../../source/Ui.h"
#endif
#endif
#include "CookData.h"
#include "CompendiumSection.h"
#ifdef BOTW_COMPANION
#include "CompanionStatus.h"
#endif
#include "Icons.h"
#ifdef BOTW_COMPANION
#include "MaterialAreas.h"
#include "MaterialPlaces.h"
#endif
#include "Reserve.h"
#include "Sale.h"
#include "SaveFile.h"
#include "SaveSource.h"
#include "Search.h"
#include "Level.h"
#include "Armor.h"

using namespace Compendium;

namespace
{
    // Everything is drawn on a canvas of ScreenW x ScreenH stretched to the 1280x720 screen: with a zoom above 1 the
    // canvas is smaller, so text, icons and rows grow together, and each tab lays itself out on what is left.
    // COMPENDIUM_ZOOM 1 is the size up to 0.1.10; 1.25 chosen on 25/11 for the console's own screen.
#ifndef COMPENDIUM_ZOOM
#define COMPENDIUM_ZOOM 1.25f
#endif
    const float Zoom = COMPENDIUM_ZOOM;
    const float ScreenW = 1280.0f / Zoom;
    const float ScreenH = 720.0f / Zoom;
    const float HeaderH = 56.0f;
    const float FooterH = 46.0f;
    // Text scales are fractions of the font's 44 px: 0.36 is 16 px on the canvas, the smallest text (times the zoom
    // on the screen).
    const float SmallText = 0.36f;

    // 0.1.15: the colours BotW Unexplored uses too (SwitchStyle); here the bars are opaque, there is no map under them.
    const glm::vec4 Background(SwitchStyle::Background);
    const glm::vec4 PanelColor(SwitchStyle::Panel);
    const glm::vec4 BarColor(SwitchStyle::BarRgb, 1.0f);
    const glm::vec4 Hairline(SwitchStyle::Hairline);
    const glm::vec4 RowAlt(SwitchStyle::Lift(0.03f));
    const glm::vec4 ChipColor(SwitchStyle::Lift(0.07f)); // a chip on the bar
    const glm::vec3 TextColor(SwitchStyle::TextColor);
    const glm::vec3 TextDim(SwitchStyle::TextDim);
    const glm::vec3 Accent(SwitchStyle::Accent);
    const glm::vec3 Gold(SwitchStyle::Gold);
    const glm::vec3 Good(SwitchStyle::Good);
    const glm::vec3 Warn(SwitchStyle::Warn);
    // The buttons' symbols in the footer, as in BotW Unexplored's (the caps it drew up to 0.1.14 without the font)
    const glm::vec3 CapColor(0.93f, 0.95f, 0.96f);
    // The effect icons come coloured from gen_icons.py (the colours of the game's icons below Link's hearts) and are
    // drawn as they are. The heart is a grey shape tinted here: red, or the yellow of extra hearts (#F0E000). The
    // clock and the time: the green of a dish's card in the pause menu (#21DA4F, Layout/Common.sblarc).
    const glm::vec4 NoTint(1.0f, 1.0f, 1.0f, 1.0f);
    const glm::vec4 HeartRed(0.93f, 0.25f, 0.28f, 1.0f);
    const glm::vec4 HeartYellow(0.94f, 0.88f, 0.0f, 1.0f);
    const glm::vec3 TimeGreen(0.129f, 0.855f, 0.31f);

    const char* DataPath = "sdmc:/switch/botw-compendium/cook-data.txt";

    Font* g_font = nullptr;
    ShapeBatch* g_shapes = nullptr;
    unsigned int g_frame = 0; // the pulse of the selection's frame
    // BotW Companion: the section on the screen (0 the map, 1 to 4 the tabs); -1 in the BotW Compendium. On the map the
    // header shows where the map's data comes from.
    int g_section = -1;
    std::string g_mapSource, g_mapSourceBrief;
    glm::vec3 g_mapDot(0.0f);
    bool g_mapHasDot = false;
#ifdef BOTW_COMPANION
    // A on a piece of the Armor tab: the places where it is got, for the map (CompendiumSection::TakeArmorRequest)
    CompendiumSection::ArmorRequest g_armorRequest;
    // A on EXP: the mini-bosses with places left (CompendiumSection::TakeBossRequest)
    CompendiumSection::BossRequest g_bossRequest;
    // A on a material of the Reserve: where it is found (CompendiumSection::TakeMaterialRequest)
    CompendiumSection::MaterialRequest g_materialRequest;
    // Y there: every material missing (CompendiumSection::TakeAreasRequest)
    std::vector<CompendiumSection::MaterialRequest> g_areasRequest;
    // The map's toast over the tab of this frame (CompendiumSection::Toast)
    std::string g_toast;
    bool g_toastWarning = false;
#endif
    glm::mat4 g_projection(1.0f);
    glm::mat4 g_identity(1.0f);

    // Screen coordinates from the top left, as on the screenshots.
    void Rect(float x, float top, float w, float h, const glm::vec4& color)
    {
        g_shapes->AddRect(x, ScreenH - top - h, x + w, ScreenH - top, color);
    }

    void RoundRect(float x, float top, float w, float h, float r, const glm::vec4& color)
    {
        // The round ends of bars and dots stay round
        const float radius = r < h * 0.5f - 0.1f ? SwitchStyle::Corner(r) : r;
        g_shapes->AddRoundedRect(x, ScreenH - top - h, x + w, ScreenH - top, radius, color);
    }

    // `baseline`: distance of the text's baseline from the top of the screen. Returns the x after the text.
    float Text(const std::string& s, float x, float baseline, float scale, const glm::vec3& color,
               int align = ALIGN_LEFT, float maxWidth = -1.0f)
    {
        g_font->AddTextToBatch(s, glm::vec2(x, ScreenH - baseline), scale, color, align, maxWidth);
        return x + (align == ALIGN_LEFT ? g_font->MeasureText(s, scale) : 0.0f);
    }

    float Width(const std::string& s, float scale)
    {
        return g_font->MeasureText(s, scale);
    }

    // The selected row of a list, as in BotW Unexplored: the Switch's pulsing cyan frame, here inside the row (the
    // rows touch each other), and a light fill. `behind`: the colour under the row.
    void SelectedRow(float x, float top, float w, float h, float r, const glm::vec4& behind)
    {
        const float inset = 4.0f;
        const float left = x + inset, right = x + w - inset;
        const float bottom = ScreenH - top - h + inset, upper = ScreenH - top - inset;
        const float radius = std::max(2.0f, r - inset);
        SwitchStyle::SelectionFrame(*g_shapes, left, bottom, right, upper, radius, g_frame, glm::vec3(behind), inset, 2.0f);
        g_shapes->AddRoundedRect(left, bottom, right, upper, radius, SwitchStyle::RowSelected);
    }

    // Cuts a text to a width, with "..." at the end.
    std::string Fit(const std::string& s, float scale, float width)
    {
        if (Width(s, scale) <= width)
            return s;
        std::string t = s;
        while (!t.empty() && Width(t + "...", scale) > width)
            t.pop_back();
        return t + "...";
    }

    // The words of a text on lines no wider than `width`.
    std::vector<std::string> Wrap(const std::string& s, float scale, float width)
    {
        std::vector<std::string> lines;
        std::string line;
        size_t start = 0;
        while (start < s.size())
        {
            size_t end = s.find(' ', start);
            if (end == std::string::npos)
                end = s.size();
            const std::string word = s.substr(start, end - start);
            const std::string longer = line.empty() ? word : line + " " + word;
            if (!line.empty() && Width(longer, scale) > width)
            {
                lines.push_back(line);
                line = word;
            }
            else
                line = longer;
            start = end + 1;
        }
        if (!line.empty())
            lines.push_back(line);
        return lines;
    }

    std::string Number(int32_t n)
    {
        char buf[32];
        snprintf(buf, sizeof(buf), "%d", n < 0 ? -n : n);
        std::string digits = buf;
        std::string out;
        for (size_t i = 0; i < digits.size(); i++)
        {
            if (i > 0 && (digits.size() - i) % 3 == 0)
                out += ',';
            out += digits[i];
        }
        return n < 0 ? "-" + out : out;
    }

    std::string Clock(int32_t seconds)
    {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d:%02d", seconds / 60, seconds % 60);
        return buf;
    }

    std::string Hearts(int32_t quarters)
    {
        char buf[16];
        if (quarters % 4 == 0)
            snprintf(buf, sizeof(buf), "%d", quarters / 4);
        else
            snprintf(buf, sizeof(buf), "%.2f", quarters / 4.0);
        return buf;
    }

    std::string Wheels(int32_t units, int perWheel)
    {
        char buf[16];
        snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(units) / perWheel);
        return buf;
    }

    // The icon of an effect, in ui/, and its tint.
    const char* EffectIcon(Effect e)
    {
        switch (e)
        {
        case AttackUp: return "AttackUp";
        case DefenseUp: return "DefenseUp";
        case MovingSpeed: return "MovingSpeed";
        case Quietness: return "Quietness";
        case ResistHot: return "ResistHot";
        case ResistCold: return "ResistCold";
        case ResistElectric: return "ResistElectric";
        case Fireproof: return "Fireproof";
        case GutsRecover: return "GutsRecover";
        case ExGutsMaxUp: return "ExGutsMaxUp";
        default: return "heart";
        }
    }

    glm::vec4 EffectTint(Effect e)
    {
        switch (e)
        {
        case LifeMaxUp: return HeartYellow;
        case EffectNone: return HeartRed;
        default: return NoTint;
        }
    }

    enum class GoalKind
    {
        Effect,  // the strongest dish with the effect
        Hearts,  // the cheapest that heals all but one heart, and the cheapest yellow-heart dish
        Stamina, // the cheapest that refills every wheel
        New,     // the dishes never made that can be made now (0.2.17)
    };

    struct Goal
    {
        const char* label;
        const char* detail;
        Effect effect;
        GoalKind kind;
        SearchResult result;
        TargetResult target;
        TargetResult hearty;
        std::vector<FoundDish> fresh = {}; // New
    };

    struct MaterialRow
    {
        int index;        // in ReservePlan::materials
        std::string name; // every material by name, found or not (no more spoiler protection: 26/11)
    };

    struct LevelRow
    {
        int index; // in LevelData::flags
        int group = 0; // ExpGroup (0.2.19)
        float level = 0.0f; // ExpGroup::Level: the enemy level it comes after
    };

    // EXP by what can be done about each enemy (0.2.19, asked by the user: which can be fought, which wait and which
    // are gone, instead of one long list)
    enum ExpGroup { ExpNow, ExpBloodMoon, ExpQuest, ExpLevel, ExpGone, ExpDone, ExpGroups };

    struct App
    {
        std::unique_ptr<CookData> cook;
        std::unique_ptr<ReserveData> reserve;
        SaveSource::Loaded loaded;
        SaveFile save;
        std::vector<PouchItem> pouch;
        int pouchCount = 0;
        int dishes = 0;
        int32_t maxHearts = 0;  // quarters
        int32_t maxStamina = 0; // 1000 = one wheel
        std::unique_ptr<ReservePlan> plan;
        std::unique_ptr<SalePlan> sale;
        std::vector<Goal> goals;
        std::vector<MaterialRow> rows;
        std::unique_ptr<LevelData> level;   // null when cook-data.txt has no level tables
        std::unique_ptr<LevelPlan> levelPlan;
        std::vector<LevelRow> levelRows;
        bool countHidden = true; // the other needs: the tiers for armor not owned, the Ancient Oven and quests
        bool wholePouch = false; // dishes from everything in the pouch, not only what is free
        bool sellPrized = false; // the sale also cooks the critters of yellow hearts and extra stamina
        int prizedFree = 0;      // how many of those critters are free
        int tab = 0;
        // One list per tab, and the Reserve's armor view (4: ListOf)
        int cursor[5] = {0, 0, 0, 0, 0};
        int scroll[5] = {0, 0, 0, 0, 0};
        int visible[5] = {0, 0, 0, 0, 0}; // rows the list shows at once (0: no scrolling list), for Left/Right
        int lines[5] = {0, 0, 0, 0, 0};   // a list in groups: its lines, items and group titles (it scrolls past visible)
        bool loading = true;           // the save is still being read
        bool computing = false;        // X or Y was pressed: the dishes are cooked again after this frame
        std::string error;
        DishCount dishCount; // made, of all the dishes there are
        int evaluated = 0; // combinations cooked by the last Compute (0: its stock was cooked before)
        // The dishes of each stock already cooked (0.2.12): Y on the Sell leaves the stock as it is, and X and Y go
        // back and forth between at most three, so the dishes are cooked once for each.
        struct Cooked
        {
            std::vector<StockItem> stock;
            std::vector<Goal> goals;
        };
        std::vector<Cooked> cooked;
        int dishPage = 0; // the Dishes tab with room for one dish: 0 the first (best), 1 the other (A)
        int expGroup = ExpNow;                      // EXP: the group shown (ZL/ZR)
        bool expStale = true;                       // its groups are worked out when the tab is next drawn
        int gridColumns = 0; // EXP: the enemies are tiles, Up/Down a row of this many, Left/Right one
        // The Reserve's armor view (Y, 0.2.2): every piece and where to get it, from cook-data's ARMORSRC lines
        std::unique_ptr<ArmorData> armorData;
        std::unique_ptr<ArmorPlan> armor;
        bool armorView = false;
        bool armorMissingOnly = false; // X there: only the pieces never had or not carried
        int armorGroup = -2; // the companion's Armor tab: the group shown (ZL/ZR), an ArmorState, -1 all, -2 none yet
    };

    // Keeps the cursor in the list and the list's window on the cursor.
    void KeepInView(int& cursor, int& scroll, int rows, int visible)
    {
        cursor = std::max(0, std::min(cursor, rows - 1));
        if (cursor < scroll)
            scroll = cursor;
        if (cursor >= scroll + visible)
            scroll = cursor - visible + 1;
        scroll = std::max(0, std::min(scroll, rows - visible));
    }

    // The list on the screen: the tab's, or the Reserve's armor view (4)
    int ListOf(const App& app)
    {
        return app.tab == 4 || (app.tab == 1 && app.armorView) ? 4 : app.tab;
    }

    // How far from the edges of a list its frame is, in the companion (0: no frame)
#ifdef BOTW_COMPANION
    constexpr float ListFrame = 3.0f;
#else
    constexpr float ListFrame = 0.0f;
#endif

    // Where the window is in a list longer than the screen: a bar on the right edge.
    void ScrollBar(float top, float height, int rows, int visible, int scroll, float right = ScreenW)
    {
        if (rows <= visible)
            return;
        const float x = right - 9, w = 5;
        RoundRect(x, top, w, height, 2.5f, SwitchStyle::Lift(0.10f));
        const float thumb = std::max(28.0f, height * visible / rows);
        RoundRect(x, top + (height - thumb) * scroll / (rows - visible), w, thumb, 2.5f, glm::vec4(Accent, 0.95f));
    }

    int32_t HeartsTarget(const App& app)
    {
        // All hearts but one: the most a living Link can be missing, give or take a quarter.
        return std::max<int32_t>(4, app.maxHearts - 4);
    }

    int32_t StaminaTarget(const App& app)
    {
        return app.maxStamina > 0 ? app.maxStamina : 1000;
    }

    uint8_t TierMask(const App& app)
    {
        uint8_t mask = (1u << OwnedReachable) | (1u << OwnedNextFairy);
        if (app.countHidden)
            mask |= (1u << ArmorNotOwned) | (1u << Crafted) | (1u << Quests);
        return mask;
    }

    const char* NameOf(const App& app, uint32_t hash)
    {
        const Actor* a = app.cook->FindActor(hash);
        if (a && a->display[0])
            return a->display;
        const char* label = app.reserve->Label(hash);
        if (label[0])
            return label;
        return a ? a->name : "?";
    }

    // A new game's pouch has nothing to cook with (0.2.20).
    bool HasIngredients(const App& app)
    {
        for (int i = 0; i < app.pouchCount; i++)
        {
            const char* name = app.pouch[i].name;
            if (strncmp(name, "Item_Cook_", 10) != 0 && (strncmp(name, "Item_", 5) == 0 || strncmp(name, "Animal_", 7) == 0 ||
                                                         strcmp(name, "BeeHome") == 0))
                return true;
        }
        return false;
    }

    // The enemy a family's rank stands for: in Master Mode the one above, Golden after Silver (the Yiga keep theirs).
    std::string RankActor(const Species& species, int rank, bool masterMode)
    {
        const std::string actor = species.ranks[rank].actor;
        const size_t end = actor.find('_', 6); // "Enemy_" and the family
        if (!masterMode || end == std::string::npos || actor.compare(0, 14, "Enemy_Assassin") == 0)
            return actor;
        const std::string family = actor.substr(0, end + 1), type = actor.substr(end + 1);
        return family + (type == "Junior" ? "Middle" : type == "Middle" ? "Senior" : type == "Dark" ? "Gold" : "Dark");
    }

    // An enemy whose counter is at its limit: more kills add no points.
    bool LevelRowDone(const LevelData& d, const LevelPlan& p, int index)
    {
        return d.flags[index].max > 0 && p.flags[index].kills >= d.flags[index].max;
    }

    // The actor name, for the item's icon; "" when unknown.
    std::string ActorName(const App& app, uint32_t hash)
    {
        const Actor* a = app.cook->FindActor(hash);
        return a ? a->name : "";
    }

    // The picture of a dish. An elixir (Item_Cook_C_17) has one per effect in the game's pouch,
    // Item_Cook_C_17_<effect>; its own is a placeholder.
    std::string DishPicture(const App& app, const CookResult& r)
    {
        std::string actor = ActorName(app, r.actor);
        if (actor != "Item_Cook_C_17" || r.effect == EffectNone)
            return actor;
        if (r.effect == LifeMaxUp)
            return actor + "_LifeMaxUp";
        if (r.effect == MovingSpeed)
            return actor + "_AllSpeed";
        return actor + "_" + EffectIcon(r.effect);
    }

    struct Part
    {
        uint32_t item;
        int count;
    };

    // The ingredients of a pot, each once with its count, in pot order.
    std::vector<Part> Parts(const uint32_t* items, int count)
    {
        std::vector<Part> parts;
        for (int i = 0; i < count; i++)
        {
            bool seen = false;
            for (Part& p : parts)
            {
                if (p.item == items[i])
                {
                    p.count++;
                    seen = true;
                }
            }
            if (!seen)
                parts.push_back({items[i], 1});
        }
        return parts;
    }

    std::string Strength(const CookResult& r)
    {
        switch (r.effect)
        {
        case LifeMaxUp:
            return "+" + std::to_string(r.vitality / 4) + (r.vitality / 4 == 1 ? " yellow heart" : " yellow hearts");
        case GutsRecover: return Wheels(r.vitality, 1000) + " wheels";
        case ExGutsMaxUp: return "+" + Wheels(r.vitality, 5) + " wheels";
        case EffectNone: return Hearts(r.life) + " hearts";
        default: return "Lv " + std::to_string(r.vitality) + "  " + Clock(r.time);
        }
    }

    // The pots of each dish of the Dishes tab whose ingredients the sale keeps (chosen by the user on 04/12, over one pot,
    // all the food and none).
    constexpr int DishPotsKept = 3;

    // The dish the Dishes tab shows first for a goal; null when there is none.
    const FoundDish* FirstDish(const Goal& g)
    {
        switch (g.kind)
        {
        case GoalKind::Effect: return g.result.found ? &g.result.best : nullptr;
        case GoalKind::Hearts: return g.target.found ? &g.target.dish : g.hearty.found ? &g.hearty.dish : nullptr;
        case GoalKind::Stamina: return g.target.found ? &g.target.dish : nullptr;
        case GoalKind::New: break; // nothing kept out of the sale for them
        }
        return nullptr;
    }

    void Compute(App& app)
    {
        const uint8_t mask = TierMask(app);
        std::vector<StockItem> stock;
        // The sale leaves out all the reserve keeps, whatever X shows (0.2.9, the user: "sem medo"; until then the
        // other needs were sold with X off)
        std::vector<StockItem> freeStock;
        for (int i = 0; i < app.plan->materialCount; i++)
        {
            const MaterialPlan& m = app.plan->materials[i];
            StockItem s;
            s.hash = m.item;
            s.count = m.Free(AllTiers);
            if (s.count > 0)
                freeStock.push_back(s);
            s.count = app.wholePouch ? m.have : m.Free(mask);
            if (s.count > 0)
                stock.push_back(s);
        }
        const int n = static_cast<int>(stock.size());
        app.prizedFree = 0;
        for (const StockItem& s : freeStock)
        {
            const Actor* a = app.cook->FindActor(s.hash);
            if (a && IsPrizedCritter(*a))
                app.prizedFree += s.count;
        }
        app.evaluated = 0;
        // A stock cooked before (Y on the Sell, X or Y back where they were): its dishes, nothing cooked again
        const auto known = std::find_if(app.cooked.begin(), app.cooked.end(), [&](const App::Cooked& c) {
            return c.stock.size() == stock.size() &&
                   std::equal(stock.begin(), stock.end(), c.stock.begin(), [](const StockItem& a, const StockItem& b) {
                       return a.hash == b.hash && a.count == b.count;
                   });
        });
        if (known != app.cooked.end())
            app.goals = known->goals;
        else
        {
            for (Goal& g : app.goals)
            {
                g.result = SearchResult();
                g.target = TargetResult();
                g.hearty = TargetResult();
                switch (g.kind)
                {
                case GoalKind::Effect:
                    // Among dishes as strong and as long, the cheaper wins: no costly food just for hearts.
                    g.result = FindBestForEffect(*app.cook, stock.data(), n, g.effect, Ranking::PriceThenHearts);
                    app.evaluated += g.result.evaluated;
                    break;
                case GoalKind::Hearts:
                    g.target = FindCheapestReaching(*app.cook, stock.data(), n, EffectNone, HeartsTarget(app));
                    g.hearty = FindCheapestReaching(*app.cook, stock.data(), n, LifeMaxUp, 4);
                    app.evaluated += g.target.evaluated + g.hearty.evaluated;
                    break;
                case GoalKind::Stamina:
                    g.target = FindCheapestReaching(*app.cook, stock.data(), n, GutsRecover, StaminaTarget(app));
                    app.evaluated += g.target.evaluated;
                    break;
                case GoalKind::New:
                    g.fresh = FindNewDishes(*app.cook, app.save, stock.data(), n, app.evaluated);
                    break;
                }
            }
            app.cooked.push_back({stock, app.goals});
        }
        // What the dishes take, kept out of the sale
        std::vector<StockItem> keep;
        for (const Goal& g : app.goals)
        {
            const FoundDish* d = FirstDish(g);
            for (int i = 0; d && i < d->itemCount; i++)
            {
                auto at = std::find_if(keep.begin(), keep.end(), [&](const StockItem& k) { return k.hash == d->items[i]; });
                if (at == keep.end())
                {
                    StockItem k;
                    k.hash = d->items[i];
                    keep.push_back(k);
                    at = keep.end() - 1;
                }
                at->count += DishPotsKept;
            }
        }
        // Every pot, over as many trips as the pouch needs (until 0.2.9 one trip, the elixirs only)
        PlanSale(*app.cook, freeStock.data(), static_cast<int>(freeStock.size()), MaxSalePots, *app.sale, !app.sellPrized,
                 keep.data(), static_cast<int>(keep.size()));
    }

    bool Load(App& app)
    {
        FILE* f = fopen(DataPath, "rb");
        if (!f)
        {
            app.error = "The game data is missing\nCopy cook-data.txt to switch/botw-compendium on the SD card.";
            return false;
        }
        std::string text;
        char buffer[16384];
        size_t n;
        while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0)
            text.append(buffer, n);
        fclose(f);

        Measure::Step("cook-data read");
        app.cook.reset(new CookData());
        app.reserve.reset(new ReserveData());
        char error[160] = {};
        if (!app.cook->Load(text.data(), text.size(), error, sizeof(error)) ||
            !app.reserve->Load(text.data(), text.size(), error, sizeof(error)))
        {
            app.error = std::string("cook-data.txt could not be read\n") + error;
            return false;
        }

        Measure::Step("cook-data parsed");
        char endNote[96];
        DataFileEnd::Describe(app.cook->fileEnd, endNote, sizeof(endNote));
        Log("cook-data.txt:", std::string(endNote));
        app.loaded = SaveSource::Load();
        if (app.loaded.kind == SaveSource::Kind::None || !app.save.Load(app.loaded.bytes.data(), app.loaded.bytes.size()))
        {
            app.error = app.loaded.message.empty() ? "The save could not be read" : "The save could not be read\n" + app.loaded.message;
            return false;
        }
        app.pouch.resize(PouchSize);
        app.pouchCount = app.save.ReadPouch(app.pouch.data(), PouchSize);
        for (int i = 0; i < app.pouchCount; i++)
            app.dishes += strncmp(app.pouch[i].name, "Item_Cook_", 10) == 0;
        app.save.GetS32("MaxHartValue", app.maxHearts);
        float stamina = 0.0f;
        if (app.save.GetF32("StaminaMax", stamina))
            app.maxStamina = static_cast<int32_t>(stamina);
        Log("Max hearts (quarters):", app.maxHearts);
        Log("Max stamina:", app.maxStamina);

        Measure::Step("save or game read");
        app.plan.reset(new ReservePlan());
        PlanReserve(*app.cook, *app.reserve, app.save, app.pouch.data(), app.pouchCount, *app.plan);
        Measure::Step("reserve planned");
        app.armorData.reset(new ArmorData());
        if (!app.armorData->Load(text.data(), text.size(), error, sizeof(error)))
        {
            app.error = std::string("cook-data.txt could not be read\n") + error;
            return false;
        }
        app.armor.reset(new ArmorPlan());
        PlanArmor(*app.reserve, app.save, app.pouch.data(), app.pouchCount, app.plan->fairies, *app.armor);
        Log("Armor: pieces:", static_cast<int>(app.armor->pieces.size()));
        Log("Armor: had:", app.armor->had);
        Log("Armor: ready now:", app.armor->ready);
        Log("Armor: ready at once:", app.armor->readyAtOnce);
        Log("Armor: sources:", static_cast<int>(app.armorData->sources.size()));
        {
            std::unique_ptr<LevelData> level(new LevelData());
            char levelError[160] = {};
            if (level->Load(text.data(), text.size(), levelError, sizeof(levelError)))
            {
                app.level = std::move(level);
                app.levelPlan.reset(new LevelPlan());
                PlanLevel(*app.level, app.save, *app.levelPlan, app.loaded.normalMode);
                for (int i = 0; i < app.level->flagCount; i++)
                    if (app.levelPlan->flags[i].counts)
                        app.levelRows.push_back({i});
                // By the points each enemy gives, the fewest first (Ganon last); the enemies whose counter is full
                // (they add nothing more) after all the others, in the same order (the user's order, 26/11).
                const LevelPlan& lp = *app.levelPlan;
                const LevelData& ld = *app.level;
                std::stable_sort(app.levelRows.begin(), app.levelRows.end(), [&](const LevelRow& a, const LevelRow& b) {
                    const bool fa = LevelRowDone(ld, lp, a.index), fb = LevelRowDone(ld, lp, b.index);
                    if (fa != fb)
                        return fb;
                    if (ld.flags[a.index].point != ld.flags[b.index].point)
                        return ld.flags[a.index].point < ld.flags[b.index].point;
                    return std::strcmp(NameOf(app, Crc32(ld.flags[a.index].actor)),
                                       NameOf(app, Crc32(ld.flags[b.index].actor))) < 0;
                });
                Log("Level points:", static_cast<int>(lp.points));
                Log("Level enemies that count:", lp.kinds);
            }
            else
                Log("No level tables:", std::string(levelError));
        }
        app.sale.reset(new SalePlan());
        app.dishCount = CountDishes(*app.cook, app.save);
        Log("Dishes made: " + std::to_string(app.dishCount.made) + " of " + std::to_string(app.dishCount.all));

        app.goals = {
            {"Mighty", "attack up", AttackUp, GoalKind::Effect, {}, {}, {}},
            {"Tough", "defense up", DefenseUp, GoalKind::Effect, {}, {}, {}},
            {"Hasty", "speed up", MovingSpeed, GoalKind::Effect, {}, {}, {}},
            {"Sneaky", "stealth up", Quietness, GoalKind::Effect, {}, {}, {}},
            {"Chilly", "heat resistance", ResistHot, GoalKind::Effect, {}, {}, {}},
            {"Spicy", "cold resistance", ResistCold, GoalKind::Effect, {}, {}, {}},
            {"Electro", "shock resistance", ResistElectric, GoalKind::Effect, {}, {}, {}},
            {"Fireproof", "flame guard", Fireproof, GoalKind::Effect, {}, {}, {}},
            {"Hearty", "yellow hearts", LifeMaxUp, GoalKind::Effect, {}, {}, {}},
            {"Enduring", "extra stamina", ExGutsMaxUp, GoalKind::Effect, {}, {}, {}},
            {"Energizing", "refill your stamina", GutsRecover, GoalKind::Stamina, {}, {}, {}},
            {"Full heal", "heal your hearts", EffectNone, GoalKind::Hearts, {}, {}, {}},
            {"New dishes", "never made", EffectNone, GoalKind::New, {}, {}, {}},
        };

        // Reserve rows: every material by name, alphabetically.
        for (int i = 0; i < app.plan->materialCount; i++)
        {
            const MaterialPlan& m = app.plan->materials[i];
            if (m.Needed(AllTiers) == 0)
                continue;
            MaterialRow row;
            row.index = i;
            row.name = NameOf(app, m.item);
            app.rows.push_back(row);
        }
        std::stable_sort(app.rows.begin(), app.rows.end(),
                         [](const MaterialRow& a, const MaterialRow& b) { return a.name < b.name; });

        Measure::Step("tables");
        Compute(app);
        Log("Computed dishes, combinations:", app.evaluated);
        Measure::Step("cooking (" + std::to_string(app.evaluated) + " combinations)");
        return true;
    }

    // ---- Drawing ----

    int RowCount(const App& app);

    // Where the numbers come from, in BotW Unexplored's words (SwitchStyle): with BotW open the save cannot be read,
    // so a copy is shown, or the game's memory.
#ifdef BOTW_COMPANION
    bool MasterModeOf(const App& app)
    {
        return g_section == 0 ? SavefileIO::LoadedSavefile && SavefileIO::MasterModeFileLoaded
                              : app.loaded.kind != SaveSource::Kind::None && !app.loaded.normalMode;
    }
#endif

    std::string SourceText(const App& app, bool brief, glm::vec3& dot, bool& hasDot)
    {
        hasDot = false;
        if (app.loaded.kind == SaveSource::Kind::None)
            return std::string();
        const SwitchStyle::Source source = app.loaded.kind == SaveSource::Kind::Live ? SwitchStyle::Source::Live
                                         : app.loaded.kind == SaveSource::Kind::Game ? SwitchStyle::Source::Save
                                                                                     : SwitchStyle::Source::Copy;
        // Master Mode: the companion's header has the mark; the BotW Compendium does not know it with the game running
        return SwitchStyle::SourceText(source, app.loaded.saveTime, false, brief, dot, hasDot);
    }

#ifdef BOTW_COMPANION
    // The fairies, beside the rupees and as them, in the header of every section: the three of the game's limit, lit the
    // ones in the pouch, and "+1" and up for the ones above it (chosen over "3/3" and over a number with three segments).
    // From 0.1.4 to 0.2.2 the next Blood Moon was there too (the moon and the play until it); on 02/12 the user gave its
    // room to the Armor tab. The moon's drawing stays, unused.
    struct StatusItem
    {
        bool moon;
        std::string text;
        glm::vec3 color;
        int fairies = 0;
    };

    constexpr float StatusScale = 0.46f, StatusGap = 14.0f;
    constexpr float FairyStep = 15.0f, FairyMissing = 0.34f;

    float StatusIconSize(const StatusItem& item)
    {
        return item.moon ? 26.0f : 30.0f;
    }

    float StatusIconWidth(const StatusItem& item)
    {
        return StatusIconSize(item) + (item.moon ? 6.0f : FairyStep * (CompanionStatus::FairyLimit - 1) + 2.0f);
    }

    std::vector<StatusItem> StatusItems()
    {
        const CompanionStatus::Status& s = CompanionStatus::Get();
        std::vector<StatusItem> items;
        if (s.hasFairies)
        {
            const int above = s.fairies - CompanionStatus::FairyLimit;
            items.push_back({false, above > 0 ? "+" + std::to_string(above) : std::string(), TextColor, s.fairies});
        }
        return items;
    }

    float StatusWidth(const std::vector<StatusItem>& items)
    {
        float w = 0.0f;
        for (const StatusItem& item : items)
            w += StatusIconWidth(item) + Width(item.text, StatusScale) + StatusGap;
        return w;
    }

    // From `x` to the right; `StatusWidth` wide, the gap after each included.
    void DrawStatus(const std::vector<StatusItem>& items, float x)
    {
        for (const StatusItem& item : items)
        {
            const float size = StatusIconSize(item), top = 27.0f - size * 0.5f;
            if (!item.moon)
                for (int i = 0; i < CompanionStatus::FairyLimit; i++)
                    Icons::Item("Animal_Insect_F", x + FairyStep * i, top, size,
                                glm::vec4(1.0f, 1.0f, 1.0f, i < item.fairies ? 1.0f : FairyMissing));
            else if (Icons::HasUi("blood-moon"))
                Icons::Ui("blood-moon", x, top, size);
            else // without the game's picture on the SD
                g_shapes->AddCircle(glm::vec2(x + size * 0.5f, ScreenH - 27.0f), 9.0f, glm::vec4(0.84f, 0.17f, 0.20f, 1.0f));
            x = Text(item.text, x + StatusIconWidth(item), 37, StatusScale, item.color) + StatusGap;
        }
    }
#endif

    void Header(const App& app)
    {
        Rect(0, 0, ScreenW, HeaderH, BarColor);
        Rect(0, HeaderH, ScreenW, 1, Hairline);
        SwitchStyle::BarLine(*g_shapes, 0.0f, ScreenW, ScreenH - HeaderH);
        // Each tab with the icon of the game's pause menu for it (on the SD, from the dump; without it, the title
        // alone): the pot of the dishes, the apple of the materials, a rupee, a skull; for the armor (0.2.3), the shirt.
        const bool companion = g_section >= 0;
        const char* compendiumTabs[] = {"Dishes", "Reserve", "Sell", "EXP"};
        const char* compendiumIcons[] = {"tab-dishes", "tab-reserve", "tab-sell", "tab-exp"};
        const char* companionTabs[] = {"Map", "Dishes", "Armor", "Reserve", "Sell", "EXP"};
        const char* companionIcons[] = {"tab-map", "tab-dishes", "tab-armor", "tab-reserve", "tab-sell", "tab-exp"};
        const char* const* tabs = companion ? companionTabs : compendiumTabs;
        const char* const* tabIcons = companion ? companionIcons : compendiumIcons;
        const int tabCount = companion ? 6 : 4;
        const int activeTab = companion ? g_section : app.tab;
        const float tabScale = 0.46f, tabBaseline = 36.0f, icon = 30.0f, iconGap = 5.0f, tabGap = 4.0f;
        // The companion has one more tab, with its icon: they are closer (0.1.7).
        float pad = companion ? 8.0f : 12.0f;
        const float cap = SwitchStyle::CapHeight(*g_font, tabScale);
        auto contentW = [&](int i) {
            return Width(SwitchStyle::Title(*g_font, tabs[i]), tabScale) + (Icons::HasUi(tabIcons[i]) ? icon + iconGap : 0.0f);
        };
        auto tabsW = [&]() {
            float w = 0.0f;
            for (int i = 0; i < tabCount; i++)
                w += contentW(i) + 2 * pad + tabGap;
            return w;
        };
        // On the right the rupees, then where the data comes from; the long form when there is room, else the date.
        bool hasRupees = app.plan != nullptr;
        int32_t rupeeCount = app.plan ? app.plan->rupees : 0;
#ifdef BOTW_COMPANION
        // Before a tab has read the save, the map's (0.2.8: the header changed shape on the first visit to a tab)
        if (!hasRupees && CompanionStatus::Get().hasRupees)
        {
            hasRupees = true;
            rupeeCount = CompanionStatus::Get().rupees;
        }
#endif
        const std::string rupees = hasRupees ? Number(rupeeCount) : std::string();
        const float rupeesW = hasRupees ? Width(rupees, 0.46f) + 40 : 0.0f;
        glm::vec3 dot;
        bool hasDot = false;
        std::string source = SourceText(app, false, dot, hasDot);
        if (companion && g_section == 0)
        {
            source = g_mapSource;
            dot = g_mapDot;
            hasDot = g_mapHasDot;
        }
#ifdef BOTW_COMPANION
        const bool master = MasterModeOf(app);
#else
        const bool master = false;
#endif
        // The title gets shorter when the zoom leaves no room for it; the companion has the sections in its place.
        std::string title = companion ? std::string() : std::string("BotW Compendium");
        float statusW = 0.0f;
#ifdef BOTW_COMPANION
        const std::vector<StatusItem> status = StatusItems();
        statusW = StatusWidth(status);
#endif
        auto room = [&]() {
            return ScreenW - ((companion ? 24 - pad : 24) + (title.empty() ? 0.0f : Width(title, 0.62f) + 16) + tabsW() + 12 + rupeesW + statusW + 16);
        };
        if (!source.empty() && !title.empty() && SwitchStyle::ChipWidth(*g_font, source, hasDot, master) + 16 > room())
            title = "Compendium";
        if (!source.empty() && SwitchStyle::ChipWidth(*g_font, source, hasDot, master) + 16 > room())
            source = companion && g_section == 0 ? g_mapSourceBrief : SourceText(app, true, dot, hasDot);
        // Only with many rupees and fairies: the tabs come closer before the source is left out.
        if (companion && !source.empty() && SwitchStyle::ChipWidth(*g_font, source, hasDot, master) + 16 > room())
            pad = 5.0f;
        if (!source.empty() && SwitchStyle::ChipWidth(*g_font, source, hasDot, master) + 16 > room())
            source.clear();
        float x = 24;
        if (!title.empty())
        {
            Text(title, 24, 38, 0.62f, Gold);
            x += Width(title, 0.62f) + 16;
        }
        else
            x = 24 - pad; // the first title at 24
        for (int i = 0; i < tabCount; i++)
        {
            const float w = contentW(i) + 2 * pad;
            const bool active = i == activeTab;
            const float left = x + pad, right = x + w - pad;
            if (active)
                SwitchStyle::TabMark(*g_shapes, left, right, ScreenH - tabBaseline);
            float tx = left;
            if (Icons::HasUi(tabIcons[i]))
            {
                const glm::vec3 c = SwitchStyle::TabTitleColor(active);
                Icons::Ui(tabIcons[i], tx, tabBaseline - cap * 0.5f - icon * 0.5f, icon, glm::vec4(c, 1.0f));
                tx += icon + iconGap;
            }
            Text(SwitchStyle::Title(*g_font, tabs[i]), tx, tabBaseline, tabScale, SwitchStyle::TabTitleColor(active));
            x += w + tabGap;
        }
        float right = ScreenW - 16;
        if (!source.empty())
            right -= SwitchStyle::Chip(*g_shapes, *g_font, source, right, ScreenH - (HeaderH - SwitchStyle::ChipHeight) / 2,
                                       true, ChipColor, hasDot ? &dot : nullptr, master) + 16;
        if (hasRupees)
        {
            const float w = Width(rupees, 0.46f);
            Text(rupees, right, 37, 0.46f, TextColor, ALIGN_RIGHT);
            Icons::Ui("rupee", right - w - 40, 12, 30);
            right -= w + 40;
        }
#ifdef BOTW_COMPANION
        DrawStatus(status, right - statusW);
#endif
    }

    // What a material is kept for beyond the armor the player has: armor not owned, the Ancient Oven, side quests.
    int32_t HiddenNeed(const MaterialPlan& m)
    {
        return m.need[ArmorNotOwned] + m.need[Crafted] + m.need[Quests];
    }

    struct Hint
    {
        std::string keys; // the buttons, by SwitchStyle's names, with spaces between
        std::string label;
        int keep;        // when the footer has no room for every hint, the lowest go first
        int toggle = -1; // a toggle after the label: 1 on, 0 off (as on a cell of BotW Unexplored's legend)
    };

    std::string DishToggleHint(const App& app);
    std::vector<int> ArmorGroups(const App& app);
    bool ArmorOnMap(const App& app);
#ifdef BOTW_COMPANION
    bool ReserveOnMap(const App& app);
    bool ReserveHasAreas(const App& app);
    bool ExpOnMap(const App& app);
    std::vector<int> ExpGroupsOf(const App& app);
#endif

    // Left and Right turn a page: only on a list longer than the screen (0.2.19: on a short one they jumped to its ends,
    // which the footer did not say).
    bool HasPages(const App& app)
    {
        const int list = ListOf(app);
        return app.visible[list] > 0 && std::max(RowCount(app), app.lines[list]) > app.visible[list];
    }

    // What the buttons do right now: only the ones that do something on this tab and on the selected row.
    std::vector<Hint> Hints(const App& app)
    {
        std::vector<Hint> hints;
        if (g_section >= 0 || (!app.loading && app.error.empty()))
            hints.push_back({"L R", g_section >= 0 ? "section" : "tab", 1});
        if (!app.loading && app.error.empty())
        {
            if (app.tab != 2 || RowCount(app) > 0)
                hints.push_back({app.tab == 3 ? "Up/Down Left/Right" : "Up/Down", "move", 0});
            // A list in groups scrolls once its items and titles pass what it shows (until 0.2.8 the items alone).
            if (HasPages(app))
                hints.push_back({"Left/Right", "page", 2});
            if (app.tab == 0)
            {
                const std::string other = DishToggleHint(app);
                if (!other.empty())
                    hints.push_back({"A", other, 3});
                hints.push_back({"Y", app.wholePouch ? "ingredients: whole pouch" : "ingredients: free only", 3});
            }
            if (app.tab == 2 && app.prizedFree > 0)
                hints.push_back({"Y", app.sellPrized ? "valuable critters: sold" : "valuable critters: kept", 3});
#ifdef BOTW_COMPANION
            if (app.tab == 4)
            {
                if (ArmorGroups(app).size() > 1) // a new game has one: what is missing
                    hints.push_back({"ZL ZR", "group", 3});
                if (ArmorOnMap(app))
                    hints.push_back({"A", "show on map", 3});
            }
            else if (app.tab != 3 && app.tab != 2)
                hints.push_back({"X", "other needs", 3, app.countHidden ? 1 : 0});
            if (app.tab == 1 && ReserveOnMap(app))
                hints.push_back({"A", "show on map", 3});
            if (app.tab == 1 && ReserveHasAreas(app))
                hints.push_back({"Y", "best areas", 3});
            if (app.tab == 3 && ExpGroupsOf(app).size() > 1)
                hints.push_back({"ZL ZR", "group", 3});
            if (app.tab == 3 && RowCount(app) > 0)
                hints.push_back({"A", ExpOnMap(app) ? "show on map" : "details", 3});
            if (app.loaded.gameRunning)
                hints.push_back({"-", "sync", 1}); // as on the map: only with the game running behind the app
#else
            if (app.tab == 1 && app.armor)
                hints.push_back({"Y", app.armorView ? "materials" : "armor", 3});
            if (app.tab == 1 && app.armorView)
                hints.push_back({"X", "only missing", 3, app.armorMissingOnly ? 1 : 0});
            else if (app.tab != 3 && app.tab != 2)
                hints.push_back({"X", "other needs", 3, app.countHidden ? 1 : 0});
#endif
        }
        hints.push_back({"+", "exit", 2});
        if (g_section >= 0) // BotW Companion: with a capital, as in the map's footer (0.1.7)
            for (Hint& h : hints)
                if (!h.label.empty())
                    h.label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(h.label[0])));
        return hints;
    }

    // The buttons of a hint, by name.
    std::vector<std::string> Keys(const std::string& keys)
    {
        std::vector<std::string> names;
        size_t start = 0;
        while (start < keys.size())
        {
            size_t end = keys.find(' ', start);
            if (end == std::string::npos)
                end = keys.size();
            if (end > start)
                names.push_back(keys.substr(start, end - start));
            start = end + 1;
        }
        return names;
    }

    // 0.1.15: a button as the Switch draws it (its symbol in the console's Nintendo Extension font, as in BotW
    // Unexplored); without that font, its name on a key cap as up to 0.1.14. Returns its width; draws it when `draw`.
    float Key(const std::string& name, float x, bool draw)
    {
        const float scale = SmallText;
        const float centerY = FooterH * 0.5f; // from the bottom
        const std::string glyphs = SwitchStyle::ButtonGlyphs(*g_font, name);
        if (!glyphs.empty())
        {
            static const float glyphScale = SwitchStyle::GlyphScale(*g_font, 23.0f);
            const float w = Width(glyphs, glyphScale);
            if (draw)
                g_font->AddTextToBatch(glyphs, glm::vec2(x, SwitchStyle::GlyphBaseline(*g_font, glyphScale, centerY)),
                                       glyphScale, CapColor);
            return w;
        }
        const float pad = 8.0f;
        const float w = Width(name, scale) + 2 * pad;
        if (draw)
        {
            RoundRect(x, ScreenH - FooterH + 10, w, FooterH - 20, 7, SwitchStyle::Lift(0.16f));
            Text(name, x + pad, ScreenH - 16, scale, TextColor);
        }
        return w;
    }

    // The hints on the right of the footer, as in BotW Unexplored: the buttons, what they do. Returns where they start.
    float DrawHints(std::vector<Hint> hints)
    {
#ifdef COMPANION_LOG_CARDS
        const std::vector<Hint> allHints = hints;
#endif
        const float scale = SmallText;
        const float keyGap = 7.0f;
        const float gap = 18.0f;
        auto keysW = [&](const Hint& h) {
            float w = 0.0f;
            for (const std::string& k : Keys(h.keys))
                w += Key(k, 0.0f, false) + 3.0f;
            return w - 3.0f;
        };
        auto hintW = [&](const Hint& h) {
            return keysW(h) + keyGap + Width(h.label, scale) + (h.toggle >= 0 ? 8.0f + SwitchStyle::ToggleWidth : 0.0f);
        };
        auto total = [&]() {
            float w = -gap;
            for (const Hint& h : hints)
                w += hintW(h) + gap;
            return w;
        };
        // With a big zoom not every hint fits: moving and tabs go first, they are learned on the first day.
        while (total() > ScreenW - 48 && hints.size() > 1)
        {
            size_t drop = 0;
            for (size_t i = 1; i < hints.size(); i++)
                if (hints[i].keep < hints[drop].keep)
                    drop = i;
            hints.erase(hints.begin() + drop);
        }
#ifdef COMPANION_LOG_CARDS
        std::string shown, wanted;
        for (const Hint& h : hints)
            shown += h.keys + "=" + h.label + "|";
        for (const Hint& h : allHints)
            wanted += h.keys + "=" + h.label + "|";
        Ui::LogHints(shown, wanted);
#endif
        const float start = ScreenW - 24 - total();
        const float baseline = ScreenH - FooterH * 0.5f + SwitchStyle::CapHeight(*g_font, scale) * 0.5f;
        float x = start;
        for (const Hint& h : hints)
        {
            for (const std::string& k : Keys(h.keys))
                x += Key(k, x, true) + 3.0f;
            x += keyGap - 3.0f;
            x = Text(h.label, x, baseline, scale, TextColor);
            if (h.toggle >= 0)
            {
                x += 8.0f;
                SwitchStyle::Toggle(*g_shapes, x + SwitchStyle::ToggleWidth, (FooterH + SwitchStyle::ToggleHeight) * 0.5f,
                                    h.toggle == 1);
                x += SwitchStyle::ToggleWidth;
            }
            x += gap;
        }
        return start;
    }

    void Footer(const App& app)
    {
        Rect(0, ScreenH - FooterH, ScreenW, FooterH, BarColor);
        Rect(0, ScreenH - FooterH, ScreenW, 1, Hairline);
        const float hintsStart = DrawHints(Hints(app));
        // 0.1.15: where the numbers come from went to the top right, as in BotW Unexplored; here, while X or Y have
        // the dishes cooked again, that it is being done.
        const float baseline = ScreenH - FooterH * 0.5f + SwitchStyle::CapHeight(*g_font, SmallText) * 0.5f;
        if (app.computing && Width("Cooking again...", SmallText) <= hintsStart - 24 - 28)
            Text("Cooking again...", 24, baseline, SmallText, Accent);
    }

    // The result of a dish on one line, with the game's icons: effect, hearts. Returns the x after it.
    float ResultLine(const CookResult& r, float x, float baseline, float scale)
    {
        const float icon = 34;
        const float top = baseline - 25;
        if (r.effect != EffectNone)
        {
            Icons::Ui(r.effect == LifeMaxUp ? "heart" : EffectIcon(r.effect), x, top, icon, EffectTint(r.effect));
            const bool timed = r.effect != LifeMaxUp && r.effect != GutsRecover && r.effect != ExGutsMaxUp;
            if (timed)
            {
                // The level, then the time in the game's green, with its clock.
                x = Text("Lv " + std::to_string(r.vitality), x + icon + 6, baseline, scale, Gold) + 16;
                Icons::Ui("clock", x, top + 2, icon - 4, glm::vec4(TimeGreen, 1.0f));
                x = Text(Clock(r.time), x + icon, baseline, scale, TimeGreen) + 18;
            }
            else
                x = Text(Strength(r), x + icon + 6, baseline, scale, Gold) + 18;
            if (r.effect == LifeMaxUp)
                return Text("and every heart", x, baseline, scale * 0.9f, TextDim);
        }
        Icons::Ui("heart", x, top, icon, HeartRed);
        return Text(Hearts(r.life), x + icon + 6, baseline, scale, Gold);
    }

    // "Critical 30%: +3 hearts or +5:00". What each bonus adds comes from cooking the pot again with it, so stamina
    // shows in wheels and a level in levels.
    std::string CritText(const App& app, const FoundDish& d)
    {
        const CookResult& r = d.result;
        std::vector<std::string> options;
        if (r.critBonuses & static_cast<uint8_t>(CritBonus::Life))
        {
            const int32_t more = Cook(*app.cook, d.items, d.itemCount, CritBonus::Life).life - r.life;
            options.push_back(more > 0 ? "+" + Hearts(more) + " hearts" : std::string("more hearts"));
        }
        if (r.critBonuses & static_cast<uint8_t>(CritBonus::Vitality))
        {
            const int32_t more = Cook(*app.cook, d.items, d.itemCount, CritBonus::Vitality).vitality - r.vitality;
            if (more <= 0)
                options.push_back("a stronger effect");
            else if (r.effect == LifeMaxUp)
                options.push_back("+" + Hearts(more) + (more == 4 ? " yellow heart" : " yellow hearts"));
            else if (r.effect == GutsRecover)
                options.push_back("+" + Wheels(more, 1000) + " wheels");
            else if (r.effect == ExGutsMaxUp)
                options.push_back("+" + Wheels(more, 5) + " wheels");
            else
                options.push_back("+" + std::to_string(more) + (more == 1 ? " level" : " levels"));
        }
        if (r.critBonuses & static_cast<uint8_t>(CritBonus::Time))
        {
            const int32_t more = Cook(*app.cook, d.items, d.itemCount, CritBonus::Time).time - r.time;
            options.push_back(more > 0 ? "+" + Clock(more) : std::string("more time"));
        }
        std::string crit = "Critical " + std::to_string(std::min(100, static_cast<int>(r.critChance))) + "%";
        for (size_t i = 0; i < options.size(); i++)
            crit += (i == 0 ? ": " : " or ") + options[i];
        return crit;
    }

    const float PartStep = 30.0f; // the height of an ingredient's line in a dish

    // A dish's name: smaller before it is cut, and on two lines when it does not fit even so.
    std::vector<std::string> NameLines(const std::string& name, float width, float& scale)
    {
        scale = 0.54f;
        while (scale > 0.46f && Width(name, scale) > width)
            scale -= 0.02f;
        if (Width(name, scale) <= width)
            return {name};
        std::vector<std::string> lines = Wrap(name, scale, width);
        if (lines.size() > 2)
        {
            std::string rest = lines[1];
            for (size_t i = 2; i < lines.size(); i++)
                rest += " " + lines[i];
            lines.resize(2);
            lines[1] = rest;
        }
        for (std::string& line : lines)
            line = Fit(line, scale, width);
        return lines;
    }

    // `top`: the baseline of the title. Returns the baseline of the last line.
    float DrawDish(const App& app, const FoundDish& d, float x, float top, float width, const std::string& title)
    {
        char name[96];
        DishName(*app.cook, d.result, name, sizeof(name));
        Text(Fit(title, SmallText, width), x, top, SmallText, Accent);
        if (NeverMade(*app.cook, app.save, d.result.actor)) // 0.2.17
        {
            const std::string mark = "NEVER MADE";
            const float w = Width(mark, SmallText) + 18, after = x + Width(Fit(title, SmallText, width), SmallText) + 12;
            const bool beside = after + w <= x + width;
            const float left = beside ? after : x + width - w, y = beside ? top - 17 : top + 150;
            RoundRect(left, y, w, 23, 11.5f, glm::vec4(Gold, 0.18f));
            Text(mark, left + 9, y + 17, SmallText, Gold);
        }
        float nameScale = 0.54f;
        const std::vector<std::string> nameLines = NameLines(name, width, nameScale);
        float y = top + 34;
        for (size_t i = 0; i < nameLines.size(); i++)
        {
            Text(nameLines[i], x, y, nameScale, TextColor);
            if (i + 1 < nameLines.size())
                y += 28;
        }

        // The dish as the game shows it in the pouch, on the right of what makes it; the lines under the name stop
        // short of it.
        const float picture = 112.0f;
        Icons::Dish(DishPicture(app, d.result), x + width - picture, y + 10, picture);
        const float textWidth = width - picture - 20;

        const uint8_t mask = TierMask(app);
        const float step = PartStep;
        const float icon = 30.0f;
        const float scale = 0.40f;
        y += step;
        for (const Part& p : Parts(d.items, d.itemCount))
        {
            // With the whole pouch, say which ingredients come out of what the Reserve tab holds back.
            std::string held;
            if (app.wholePouch)
            {
                const MaterialPlan* m = app.plan->Find(p.item);
                const int32_t reserved = m ? p.count - m->Free(mask) : 0;
                if (reserved > 0)
                    held = std::to_string(std::min(reserved, p.count)) + " reserved";
            }
            const float heldWidth = held.empty() ? 0.0f : Width(held, SmallText) + 16;
            Icons::Item(ActorName(app, p.item), x + 4, y - 7 - icon / 2, icon);
            const std::string line = std::to_string(p.count) + "x " + NameOf(app, p.item);
            const float after = Text(Fit(line, scale, textWidth - 44 - heldWidth), x + 44, y, scale, TextColor);
            if (!held.empty())
                Text(held, after + 16, y, SmallText, Warn);
            y += step;
        }
        y += 38 - step;
        ResultLine(d.result, x, y, 0.42f);
        // What it sells for is in the Sell tab.
        y += 30;
        Text(Fit(CritText(app, d), SmallText, textWidth), x, y, SmallText, TextDim);
        return y;
    }

    struct ShownDish
    {
        const FoundDish* dish;
        std::string title;
        std::string brief; // what A says to switch to it when only one dish fits
    };

    // Two dishes side by side: two dishes of five different ingredients do not fit one under the other, and this way
    // the lines of one can be compared with the other's.
    void DrawDishes(const App& app, const std::vector<ShownDish>& shown, float x, float top, float width)
    {
        const float gap = 44;
        const float w = (width - gap) / 2;
        float bottom = top;
        for (size_t i = 0; i < shown.size() && i < 2; i++)
            bottom = std::max(bottom, DrawDish(app, *shown[i].dish, x + i * (w + gap), top, w, shown[i].title));
        if (shown.size() > 1)
            Rect(x + w + gap / 2, top - 16, 1, bottom - top + 26, Hairline);
    }

    // The short result in the list on the left.
    std::string Summary(const App& app, const Goal& g, bool& found)
    {
        const char* nothing = app.wholePouch ? "nothing" : "nothing free";
        switch (g.kind)
        {
        case GoalKind::Effect:
            found = g.result.found;
            return found ? Strength(g.result.best.result) : nothing;
        case GoalKind::Hearts:
            found = g.target.found || g.hearty.found;
            if (g.target.found)
                return Hearts(g.target.dish.result.life) + " hearts";
            return g.hearty.found ? "hearty dish" : nothing;
        case GoalKind::Stamina:
            found = g.target.found;
            return found ? Strength(g.target.dish.result) : nothing;
        case GoalKind::New:
            found = !g.fresh.empty();
            return found ? std::to_string(g.fresh.size()) + " to cook" : nothing;
        }
        found = false;
        return "";
    }

    // The dishes of a goal: the best and the cheapest as strong, or the cheapest reaching the target.
    std::vector<ShownDish> ShownDishes(const App& app, const Goal& g)
    {
        std::vector<ShownDish> shown;
        switch (g.kind)
        {
        case GoalKind::Effect:
        {
            if (!g.result.found)
                break;
            shown.push_back({&g.result.best, "BEST", "best"});
            const FoundDish& c = g.result.cheapest;
            if (c.itemCount > 0 && c.cost < g.result.best.cost)
                shown.push_back({&c, "CHEAPEST AS STRONG", "cheapest"});
            break;
        }
        case GoalKind::Hearts:
        {
            const std::string target = Hearts(HeartsTarget(app));
            const std::string all = Hearts(app.maxHearts);
            if (g.target.found)
                shown.push_back({&g.target.dish,
                                 g.target.reached ? "CHEAPEST TO HEAL " + target + " OF " + all + " HEARTS"
                                                  : "NOTHING HEALS " + target + " HEARTS: THE MOST",
                                 "cheapest"});
            // Its result line says the rest: "and every heart".
            if (g.hearty.found)
                shown.push_back({&g.hearty.dish, "OR ANY YELLOW-HEART DISH", "yellow hearts"});
            break;
        }
        case GoalKind::Stamina:
        {
            const std::string wheels = Wheels(StaminaTarget(app), 1000);
            if (g.target.found)
                shown.push_back({&g.target.dish,
                                 g.target.reached ? "CHEAPEST TO REFILL YOUR " + wheels + " WHEELS"
                                                  : "NOTHING REFILLS " + wheels + " WHEELS: THE MOST",
                                 "cheapest"});
            break;
        }
        case GoalKind::New: break; // a list of its own (DrawNewDishes)
        }
        return shown;
    }

    // The list on the left: as wide as the longest name and result need, a third of the screen or more.
    float DishListW(const App& app)
    {
        float label = 0.0f;
        for (const Goal& g : app.goals)
            label = std::max(label, Width(g.label, 0.44f));
        const float w = 64 + label + 24 + Width("+20 yellow hearts", 0.38f) + 28;
        return std::min(ScreenW * 0.45f, std::max(w, std::min(400.0f, ScreenW * 0.3125f)));
    }

    // Two dishes side by side need 640 px; with less, one dish and A for the other.
    bool TwoDishColumns(const App& app)
    {
        return ScreenW - DishListW(app) - 80 >= 640;
    }

    // The dishes never made: a line each, the picture, the name and what goes in the pot, as many as fit on a page.
    const float NewDishH = 58.0f, PouchWarningH = 26.0f;

    // With the whole pouch its warning takes a line above them (0.2.18: the last one was cut)
    int NewDishesOnPage(const App& app)
    {
        const float top = HeaderH + 12 + 30 + 18 + (app.wholePouch ? PouchWarningH : 0.0f);
        return std::max(1, static_cast<int>((ScreenH - FooterH - 8 - top) / NewDishH));
    }

    int NewDishPages(const App& app)
    {
        const int dishes = static_cast<int>(app.goals[app.cursor[0]].fresh.size());
        return (dishes + NewDishesOnPage(app) - 1) / NewDishesOnPage(app);
    }

    void DrawNewDishes(const App& app, const Goal& g, float x, float top, float width)
    {
        const int onPage = NewDishesOnPage(app), pages = NewDishPages(app);
        const int page = std::min(app.dishPage, std::max(0, pages - 1));
        for (int row = 0; row < onPage && page * onPage + row < static_cast<int>(g.fresh.size()); row++)
        {
            const FoundDish& d = g.fresh[page * onPage + row];
            const float y = top + row * NewDishH;
            const Actor* dish = app.cook->FindActor(d.result.actor);
            Icons::Dish(DishPicture(app, d.result), x, y + 3, NewDishH - 10);
            std::string what;
            float icons = x + width;
            const std::vector<Part> parts = Parts(d.items, d.itemCount);
            for (const Part& p : parts)
                what += (what.empty() ? "" : ", ") + (p.count > 1 ? std::to_string(p.count) + "x " : std::string()) +
                        NameOf(app, p.item);
            for (size_t i = parts.size(); i-- > 0;)
                for (int k = 0; k < parts[i].count; k++)
                {
                    icons -= 32;
                    Icons::Item(ActorName(app, parts[i].item), icons, y + 11, 30);
                }
            const float textX = x + NewDishH + 4, room = icons - 16 - textX;
            Text(Fit(dish && dish->display[0] ? dish->display : "?", 0.40f, room), textX, y + 23, 0.40f, TextColor);
            Text(Fit(what, SmallText, room), textX, y + 45, SmallText, TextDim);
            if (row > 0)
                Rect(x, y - 2, width, 1, Hairline);
        }
    }

    std::string DishToggleHint(const App& app)
    {
        if (app.goals.empty())
            return "";
        if (app.goals[app.cursor[0]].kind == GoalKind::New)
            return NewDishPages(app) > 1 ? "next page" : "";
        if (TwoDishColumns(app))
            return "";
        const std::vector<ShownDish> shown = ShownDishes(app, app.goals[app.cursor[0]]);
        if (shown.size() < 2)
            return "";
        return shown[app.dishPage ? 0 : 1].brief;
    }

    void DishesTab(App& app)
    {
        const float listW = DishListW(app);
        const float top = HeaderH + 12;
        const float rowH = std::min(46.0f, (ScreenH - HeaderH - FooterH - 16) /
                                               static_cast<float>(std::max<size_t>(1, app.goals.size())));
        const float icon = std::min(40.0f, rowH - 6);
        app.visible[0] = 0;
        Rect(0, HeaderH + 1, listW, ScreenH - HeaderH - FooterH - 1, PanelColor);
        SwitchStyle::PanelFrame(*g_shapes, 0.0f, FooterH, listW, ScreenH - HeaderH - 1, ListFrame);
        for (size_t i = 0; i < app.goals.size(); i++)
        {
            const Goal& g = app.goals[i];
            const float y = top + i * rowH;
            if (static_cast<int>(i) == app.cursor[0])
                SelectedRow(12, y, listW - 24, rowH - 4, 8, PanelColor);
            if (g.kind == GoalKind::New)
                Icons::Dish("Item_Cook_A_01", 18, y + (rowH - 4 - icon) / 2, icon);
            else
                Icons::Ui(g.kind == GoalKind::Hearts ? "heart" : (g.effect == LifeMaxUp ? "heart" : EffectIcon(g.effect)), 18,
                          y + (rowH - 4 - icon) / 2, icon, EffectTint(g.kind == GoalKind::Hearts ? EffectNone : g.effect));
            const float baseline = y + (rowH - 4) / 2 + 7;
            Text(g.label, 24 + icon, baseline, 0.44f, TextColor);
            bool found = false;
            const std::string summary = Summary(app, g, found);
            Text(summary, listW - 28, baseline, 0.38f, found ? Gold : TextDim, ALIGN_RIGHT);
        }

        const Goal& g = app.goals[app.cursor[0]];
        const float x = listW + 40;
        const float width = ScreenW - x - 40;
        float y = top + 30;
        std::string heading = std::string(g.label) + " (" + g.detail + ")";
        if (g.kind == GoalKind::New)
        {
            heading = "Made: " + std::to_string(app.dishCount.made) + " of " + std::to_string(app.dishCount.all) + " dishes";
            if (NewDishPages(app) > 1)
                heading += "   page " + std::to_string(std::min(app.dishPage, NewDishPages(app) - 1) + 1) + " of " +
                           std::to_string(NewDishPages(app));
        }
        Text(Fit(heading, 0.40f, width), x, y, 0.40f, TextDim);
        if (app.wholePouch)
        {
            // Beside the heading when there is room, else under it; over the new dishes always under, as their pages count.
            const std::string warn = "Whole pouch: may use what the Reserve tab holds back";
            if (g.kind != GoalKind::New && Width(heading, 0.40f) + 32 + Width(warn, SmallText) <= width)
                Text(warn, ScreenW - 40, y, SmallText, Warn, ALIGN_RIGHT);
            else
            {
                y += PouchWarningH;
                Text(Fit(warn, SmallText, width), x, y, SmallText, Warn);
            }
        }
        const std::string nothing = !HasIngredients(app) ? "No ingredients in the pouch yet."
                                    : app.wholePouch  ? "Nothing in the pouch makes this."
                                    : app.countHidden ? "Nothing free makes this. Y searches the whole pouch, X stops "
                                                        "counting the other needs."
                                                      : "Nothing free makes this. Y searches the whole pouch.";
        const std::vector<ShownDish> shown = ShownDishes(app, g);
        if (!g.fresh.empty())
            DrawNewDishes(app, g, x, y + 18, width);
        else if (shown.empty())
            Text(nothing, x, y + 50, 0.42f, TextColor, ALIGN_LEFT, width);
        else if (TwoDishColumns(app))
            DrawDishes(app, shown, x, y + 42, width);
        else
        {
            const size_t i = std::min(static_cast<size_t>(app.dishPage), shown.size() - 1);
            std::string title = shown[i].title;
            if (shown.size() > 1)
                title += "   " + std::to_string(i + 1) + " of " + std::to_string(shown.size());
            DrawDish(app, *shown[i].dish, x, y + 42, width, title);
        }
    }

    // 0.1.17, the user's review of 26/11 ("Tudo um listão enorme não é muito legal de navegar e descobrir"): the
    // numbers that were lines of text at the top of Reserve, Sell and EXP, each in a card; Reserve and Sell a short
    // list in groups with the selected item on the right, as in Dishes; the enemies of EXP in tiles.
    const float CardH = 64.0f;
    const glm::vec4 CardColor(SwitchStyle::Lift(0.045f));
    const glm::vec4 TrackColor(SwitchStyle::Lift(0.12f));

    struct Stat
    {
        std::string label;
        std::string value;
        glm::vec3 color;
        std::string extra; // after the value, dim
        std::string note;  // at the card's right end, dim
        float bar;         // 0 to 1: a bar between the value and the note; < 0 for none
        float weight;      // the card's share of the width
    };

    Stat MakeStat(const std::string& label, const std::string& value, const glm::vec3& color, const std::string& extra,
                  float weight)
    {
        return {label, value, color, extra, std::string(), -1.0f, weight};
    }

    // A row of cards across the screen. Returns the y under them.
    float StatCards(const std::vector<Stat>& stats, float top)
    {
        const float gap = 12.0f, left = 24.0f;
        float weights = 0.0f;
        for (const Stat& s : stats)
            weights += s.weight;
        const float room = ScreenW - 2 * left - gap * (stats.size() - 1);
        float x = left;
        for (const Stat& s : stats)
        {
            const float w = room * s.weight / weights;
            RoundRect(x, top, w, CardH, 10, CardColor);
            Text(Fit(s.label, SmallText, w - 32), x + 16, top + 23, SmallText, TextDim);
            float after = Text(s.value, x + 16, top + 52, 0.54f, s.color);
            const float noteW = s.note.empty() ? 0.0f : Width(s.note, SmallText) + 14;
            if (!s.extra.empty())
            {
                const float space = x + w - 16 - noteW - (after + 10) - (s.bar >= 0.0f ? 60 : 0);
                if (space > 30)
                    after = Text(Fit(s.extra, SmallText, space), after + 10, top + 51, SmallText, TextDim);
            }
            if (s.bar >= 0.0f)
            {
                const float bx = after + 14, bw = x + w - 16 - noteW - bx;
                if (bw > 40)
                {
                    RoundRect(bx, top + 41, bw, 8, 4, TrackColor);
                    if (s.bar > 0.0f)
                        RoundRect(bx, top + 41, std::max(8.0f, bw * std::min(1.0f, s.bar)), 8, 4, glm::vec4(s.color, 1.0f));
                }
            }
            if (!s.note.empty())
                Text(s.note, x + w - 16, top + 51, SmallText, TextDim, ALIGN_RIGHT);
            x += w + gap;
        }
        return top + CardH;
    }

    struct GroupTitle
    {
        std::string text;
        glm::vec3 color;
    };

    const float ListLine = 34.0f;

    float ListWidth()
    {
        return std::min(430.0f, ScreenW * 0.42f);
    }

    // A list in groups on the left, from `top` to `bottom`: each group's title on a line of its own, then its items.
    // `groupOf[i]` is the group of the i-th item, in order; the cursor counts the items only, and the title over the
    // first item of a group comes into view with it. `drawItem(i, top)` draws one item's line.
    template <typename DrawItem>
    void GroupedList(App& app, int tab, const std::vector<int>& groupOf, const std::vector<GroupTitle>& titles, float top,
                     float bottom, DrawItem drawItem)
    {
        const float w = ListWidth();
        Rect(0, top, w, bottom - top, PanelColor);
        SwitchStyle::PanelFrame(*g_shapes, 0.0f, ScreenH - bottom, w, ScreenH - top, ListFrame);
        std::vector<int> lines; // an item, or -1 - its group for a title
        std::vector<int> lineOf(groupOf.size(), 0);
        for (size_t i = 0; i < groupOf.size(); i++)
        {
            if ((i == 0 || groupOf[i] != groupOf[i - 1]) && !titles[groupOf[i]].text.empty()) // a group may have no title
                lines.push_back(-1 - groupOf[i]);
            lineOf[i] = static_cast<int>(lines.size());
            lines.push_back(static_cast<int>(i));
        }
        const int count = static_cast<int>(lines.size());
        const int visible = std::max(1, static_cast<int>((bottom - top - 8) / ListLine));
        app.visible[tab] = visible;
        app.lines[tab] = count;
        if (groupOf.empty())
            return;
        int& cursor = app.cursor[tab];
        int& scroll = app.scroll[tab];
        cursor = std::max(0, std::min(cursor, static_cast<int>(groupOf.size()) - 1));
        int line = lineOf[cursor];
        KeepInView(line, scroll, count, visible);
        if (line > 0 && lines[line - 1] < 0 && scroll == line)
            scroll--;
        for (int l = scroll; l < count && l < scroll + visible; l++)
        {
            const float ry = top + 4 + (l - scroll) * ListLine;
            if (lines[l] < 0)
            {
                const GroupTitle& title = titles[-1 - lines[l]];
                Text(title.text, 20, ry + 26, SmallText, title.color);
                continue;
            }
            if (lines[l] == cursor)
                SelectedRow(6, ry, w - 18, ListLine, 8, PanelColor);
            drawItem(lines[l], ry);
        }
        ScrollBar(top + 4, visible * ListLine, count, visible, scroll, w - ListFrame); // inside the frame
    }

    // "★2–4": the stars of an armor's upgrades
    std::string Stars(int from, int to)
    {
        const std::string star = "\xE2\x98\x85";
        return from == to ? star + std::to_string(to) : star + std::to_string(from) + "\xE2\x80\x93" + std::to_string(to);
    }

    struct ReserveItem
    {
        int group;      // 0 short for the armor in the pouch, 1 short for the rest, 2 enough
        int row;        // in app.rows
        int32_t amount; // what is missing, or what is free
    };

    // The materials in three groups, the most missing (or the most free) first.
    std::vector<ReserveItem> ReserveItems(const App& app)
    {
        const uint8_t mask = TierMask(app);
        std::vector<ReserveItem> items;
        for (size_t i = 0; i < app.rows.size(); i++)
        {
            const MaterialPlan& m = app.plan->materials[app.rows[i].index];
            const int32_t ownShort = std::max(0, m.need[OwnedReachable] + m.need[OwnedNextFairy] - m.have);
            const int32_t shortBy = m.Needed(mask) - m.have;
            if (ownShort > 0)
                items.push_back({0, static_cast<int>(i), ownShort});
            else if (shortBy > 0)
                items.push_back({1, static_cast<int>(i), shortBy});
            else
                items.push_back({2, static_cast<int>(i), m.Free(mask)});
        }
        std::stable_sort(items.begin(), items.end(), [](const ReserveItem& a, const ReserveItem& b) {
            if (a.group != b.group)
                return a.group < b.group;
            return a.amount > b.amount;
        });
        return items;
    }

    // The name and the picture of what a material is held back for.
    std::string UseName(const App& app, const MaterialUse& u)
    {
        if (u.tier == Quests)
            return u.what < static_cast<uint32_t>(app.reserve->questCount) ? app.reserve->quests[u.what].title : "?";
        return NameOf(app, u.what);
    }

    std::string UseIcon(const App& app, const MaterialUse& u)
    {
        if (u.tier == Crafted)
        {
            for (int i = 0; i < app.reserve->craftCount; i++)
                if (app.reserve->crafts[i].hash == u.what)
                    return app.reserve->crafts[i].name;
            return "";
        }
        if (u.tier == Quests)
            return "";
        const ArmorEntry* a = app.reserve->FindArmor(u.what);
        return a ? a->name : "";
    }

    // After the name: the stars of an armor's upgrades; for a piece not owned, "make" when the Ancient Oven makes it.
    std::string UseTag(const MaterialUse& u)
    {
        if (u.tier != OwnedReachable && u.tier != ArmorNotOwned)
            return "";
        if (u.toStar == 0)
            return "make";
        const std::string stars = Stars(std::max(1, u.fromStar), u.toStar);
        return u.fromStar == 0 ? "make, " + stars : stars;
    }

    // What a material asks for, by its group: for the upgrades of the armor in the pouch only the upgrades (as the group
    // is sorted); for the rest every need counted (the others when X counts them). And what is left over.
    struct ReserveGoal
    {
        int32_t have, goal, spare;
    };

    ReserveGoal GoalOf(const App& app, const ReserveItem& it)
    {
        const MaterialPlan& m = app.plan->materials[app.rows[it.row].index];
        const uint8_t mask = TierMask(app);
        const int32_t goal = it.group == 0 ? m.need[OwnedReachable] + m.need[OwnedNextFairy] : m.Needed(mask);
        return {m.have, goal, m.Free(mask)};
    }

    // The colour of a bar by the group, as the detail's bar has always been.
    glm::vec3 GoalBarColor(const ReserveItem& it)
    {
        return it.group == 0 ? Warn : it.group == 1 ? TextDim : Good;
    }

    // The colour of a material by its group: missing for the upgrades, missing for the rest, enough.
    glm::vec3 GroupColor(const ReserveItem& it, const ReserveGoal& g)
    {
        if (it.group == 0)
            return Warn;
        if (it.group == 1)
            return TextColor;
        return g.spare > 0 || g.goal > 0 ? Good : TextDim;
    }

    // The text after a material, in the list (short) and on top of the detail: what you have of the goal, as "3/45" (as
    // the map's legend counts), or what is left over when it is enough (chosen by the user, 27/11, over "42 more" and
    // over the bar alone).
    std::string GoalText(const ReserveItem& it, const ReserveGoal& g, bool detail)
    {
        if (it.group == 2 && g.spare > 0)
            return detail ? Number(g.spare) + " spare" : "+" + Number(g.spare);
        if (g.goal == 0)
            return std::string();
        return Number(g.have) + "/" + Number(g.goal);
    }

    // A small bar: what you have of the goal (full when it is enough).
    void MiniBar(float x, float top, float w, const ReserveItem& it, const ReserveGoal& g)
    {
        RoundRect(x, top, w, 8, 4, SwitchStyle::Lift(0.10f));
        const float part = g.goal > 0 ? std::min(1.0f, static_cast<float>(g.have) / static_cast<float>(g.goal)) : 1.0f;
        if (part > 0.0f)
            RoundRect(x, top, std::max(8.0f, w * part), 8, 4, glm::vec4(GoalBarColor(it), 1.0f));
    }

#ifdef BOTW_COMPANION
    // The sources of a material on the map, as "Ore deposits 1,932 · Taluses 40"; empty when it has no place there.
    std::string SourcesText(uint32_t item, bool masterMode)
    {
        const Data::MaterialSource* first = nullptr;
        const int count = Data::SourcesOf(item, first, masterMode);
        std::string text;
        for (int i = 0; i < count; i++)
        {
            const Data::PlaceGroup& group = Data::PlaceGroups[first[i].group];
            text += (i > 0 ? " \xC2\xB7 " : "") + std::string(group.label);
            if (group.kind == Data::PlaceKind::Points)
                text += " " + Number(group.count);
        }
        return text;
    }

    // Whether A has somewhere to go: a material with a place on the map.
    bool ReserveOnMap(const App& app)
    {
        const std::vector<ReserveItem> items = ReserveItems(app);
        const Data::MaterialSource* first = nullptr;
        return app.cursor[1] >= 0 && app.cursor[1] < static_cast<int>(items.size()) &&
               Data::SourcesOf(app.plan->materials[app.rows[items[app.cursor[1]].row].index].item, first,
                               !app.loaded.normalMode) > 0;
    }

    CompendiumSection::MaterialRequest MapRequest(const App& app, const ReserveItem& it)
    {
        const uint32_t item = app.plan->materials[app.rows[it.row].index].item;
        return {item, app.rows[it.row].name, GoalText(it, GoalOf(app, it), false), Icons::ItemPath(ActorName(app, item))};
    }

    // Whether a material is missing and has a place of its own, for the areas of Y
    bool InAreas(const App& app, const ReserveItem& it)
    {
        const Data::MaterialSource* first = nullptr;
        const int sources = it.group < 2 ? Data::SourcesOf(app.plan->materials[app.rows[it.row].index].item, first,
                                                        !app.loaded.normalMode) : 0;
        for (int i = 0; i < sources; i++)
            if (Data::CountsForAreas(Data::PlaceGroups[first[i].group]))
                return true;
        return false;
    }

    bool ReserveHasAreas(const App& app)
    {
        const std::vector<ReserveItem> items = ReserveItems(app);
        return std::any_of(items.begin(), items.end(), [&](const ReserveItem& it) { return InAreas(app, it); });
    }

    // Y (0.2.16): the map, with the areas that have the most of the materials missing: those of the upgrades first, and
    // the others while X counts them. Empty when none of them has a place of its own.
    std::vector<CompendiumSection::MaterialRequest> ReserveMissing(const App& app)
    {
        std::vector<CompendiumSection::MaterialRequest> missing;
        for (const ReserveItem& it : ReserveItems(app))
            if (InAreas(app, it))
                missing.push_back(MapRequest(app, it));
        return missing;
    }

    // A: the map, with the places of the material alone.
    void ReserveShowOnMap(const App& app)
    {
        if (!ReserveOnMap(app))
            return;
        g_materialRequest = MapRequest(app, ReserveItems(app)[app.cursor[1]]);
    }
#endif

    // The selected material: have against needed, then what it is for by name, in four short sections.
    void ReserveDetail(const App& app, const ReserveItem& it, float x, float top, float width)
    {
        const ReservePlan& p = *app.plan;
        const uint8_t mask = TierMask(app);
        const MaterialPlan& m = p.materials[app.rows[it.row].index];
        const ReserveGoal goal = GoalOf(app, it);
        const int32_t needed = goal.goal;
        const int32_t shortBy = needed - m.have;
        const int32_t free = m.Free(mask);
        float y = top + 40;
        Icons::Item(ActorName(app, m.item), x, y - 33, 44);
        const std::string status = GoalText(it, goal, true);
        const glm::vec3 color = it.group == 2 && free == 0 ? TextDim : GroupColor(it, goal);
        const float statusW = Width(status, 0.46f);
        Text(Fit(app.rows[it.row].name, 0.50f, width - 56 - statusW - 20), x + 56, y, 0.50f, TextColor);
        Text(status, x + width, y, 0.46f, color, ALIGN_RIGHT);

        // Have against needed: the needed part of the bar lighter, what you have over it.
        y += 22;
        const float most = static_cast<float>(std::max<int32_t>(1, std::max(m.have, needed)));
        RoundRect(x, y, width, 12, 6, SwitchStyle::Lift(0.07f));
        if (needed > 0)
            RoundRect(x, y, std::max(12.0f, width * needed / most), 12, 6, SwitchStyle::Lift(0.16f));
        if (m.have > 0)
            RoundRect(x, y, std::max(12.0f, width * m.have / most), 12, 6,
                      glm::vec4(shortBy > 0 ? GoalBarColor(it) : Good, 1.0f));
        y += 46; // nothing under the bar: the fraction on top says it
#ifdef BOTW_COMPANION
        // Where it is found (0.2.15): the sources A shows on the map
        const std::string where = SourcesText(m.item, !app.loaded.normalMode);
        if (!where.empty())
        {
            Text(Fit(where, SmallText, width), x, y - 10, SmallText, Accent);
            y += 24;
        }
#endif

        // What it is for: each thing by name and picture, the most first, in sections. The upgrades that wait for
        // another Great Fairy are among the upgrades (their stars say it).
        struct Section
        {
            Tier tier;
            const char* title;
            std::vector<const MaterialUse*> uses;
            int32_t total;
        };
        Section sections[] = {{OwnedReachable, "Upgrades", {}, 0},
                              {ArmorNotOwned, "Armor to get", {}, 0},
                              {Crafted, "Ancient Oven", {}, 0},
                              {Quests, "Side quests", {}, 0}};
        int present = 0;
        for (Section& s : sections)
        {
            for (int i = 0; i < p.useCount; i++)
                if (p.uses[i].item == m.item && p.uses[i].tier == s.tier)
                {
                    s.uses.push_back(&p.uses[i]);
                    s.total += p.uses[i].amount;
                }
            std::stable_sort(s.uses.begin(), s.uses.end(),
                             [](const MaterialUse* a, const MaterialUse* b) { return a->amount > b->amount; });
            present += !s.uses.empty();
        }
        // Lines: a title for each section, and its things as long as there is room, the later sections keeping one
        // line each; a section cut short says how many more on its last line.
        const float lineH = 27.0f, titleH = 28.0f;
        int budget = static_cast<int>((ScreenH - FooterH - 8 - y - present * titleH) / lineH);
        int later = present;
        const float iconX = x, numX = x + 70, nameX = x + 82;
        for (const Section& s : sections)
        {
            if (s.uses.empty())
                continue;
            later--;
            const int lines = std::min(static_cast<int>(s.uses.size()), std::max(1, budget - later));
            budget -= lines;
            const bool counted = s.tier == OwnedReachable || app.countHidden;
            const glm::vec3 titleColor = s.tier == OwnedReachable ? Warn : TextDim;
            const float after = Text(s.title, x, y + 4, SmallText, counted ? titleColor : TextDim);
            Text(Number(s.total) + (counted ? std::string() : "  not counted"), after + 12, y + 4, SmallText, TextDim);
            y += titleH;
            const bool cut = lines < static_cast<int>(s.uses.size());
            const int shown = cut && lines > 1 ? lines - 1 : lines;
            for (int k = 0; k < shown; k++)
            {
                const MaterialUse& u = *s.uses[k];
                const std::string icon = UseIcon(app, u);
                if (!icon.empty())
                    Icons::Item(icon, iconX, y - 21, 26);
                Text(Number(u.amount), numX, y, 0.38f, counted ? TextColor : TextDim, ALIGN_RIGHT);
                std::string tag = UseTag(u);
                if (cut && lines == 1)
                    tag += (tag.empty() ? "" : "   ") + std::string("+") + std::to_string(s.uses.size() - 1) + " more";
                const float tagW = tag.empty() ? 0.0f : Width(tag, SmallText) + 12;
                const float end = Text(Fit(UseName(app, u), 0.38f, x + width - nameX - tagW), nameX, y, 0.38f,
                                       counted ? TextColor : TextDim);
                if (!tag.empty())
                    Text(tag, end + 12, y, SmallText, u.tier == OwnedReachable && counted ? Gold : TextDim);
                y += lineH;
            }
            if (cut && lines > 1)
            {
                Text("and " + std::to_string(s.uses.size() - shown) + " more", nameX, y, SmallText, TextDim);
                y += lineH;
            }
        }
    }

    void ReserveTab(App& app)
    {
        const ReservePlan& p = *app.plan;
        const uint8_t mask = TierMask(app);
        const int32_t rest = p.rupeesNeeded[ArmorNotOwned] + p.rupeesNeeded[Crafted] + p.rupeesNeeded[Quests];
        const int32_t own = p.rupeesNeeded[OwnedReachable] + p.rupeesNeeded[OwnedNextFairy];
        const float top =
            StatCards({MakeStat("Great Fairies", std::to_string(p.fairies), TextColor, "of 4", 0.7f),
                       MakeStat("Upgrades left", std::to_string(p.ownedUpgradesLeft[0]), TextColor,
                                p.ownedUpgradesLeft[1] > 0 ? "+" + std::to_string(p.ownedUpgradesLeft[1]) + " after another fairy"
                                                           : std::string(),
                                1.25f),
                       MakeStat("Rupees: fountains", Number(own), p.rupees >= own ? Good : Gold, std::string(), 1.0f),
                       MakeStat("Rupees: armor, oven", app.countHidden ? Number(rest) : std::string("not counted"),
                                app.countHidden ? (p.rupees >= p.RupeesNeeded(mask) ? Good : Gold) : TextDim,
                                std::string(), 0.95f)},
                      HeaderH + 14) +
            14;
        const float bottom = ScreenH - FooterH;
        const std::vector<ReserveItem> items = ReserveItems(app);
        if (items.empty())
        {
            app.visible[1] = 0;
            Text("Nothing to hold back: no armor, purchase or quest needs your materials.", 28, top + 40, 0.40f, TextDim,
                 ALIGN_LEFT, ScreenW - 56);
            return;
        }
        int counts[3] = {0, 0, 0};
        std::vector<int> groupOf;
        for (const ReserveItem& it : items)
        {
            counts[it.group]++;
            groupOf.push_back(it.group);
        }
        const std::vector<GroupTitle> titles = {{"For upgrades   " + std::to_string(counts[0]), Warn},
                                                {"For new armor, oven, quests   " + std::to_string(counts[1]), TextDim},
                                                {"Enough   " + std::to_string(counts[2]), Good}};
        const float listW = ListWidth();
        GroupedList(app, 1, groupOf, titles, top, bottom, [&](int i, float ry) {
            const ReserveItem& it = items[i];
            const MaterialPlan& m = p.materials[app.rows[it.row].index];
            const float baseline = ry + 23;
            Icons::Item(ActorName(app, m.item), 20, ry + 4, 26);
            // A small bar in a column of its own, as the detail's, and the fraction after it (27/11, at the user's word:
            // a bar instead of "short 38")
            const ReserveGoal goal = GoalOf(app, it);
            const std::string amount = GoalText(it, goal, false);
            const float barW = 84, barRight = listW - 26 - 96;
            Text(Fit(app.rows[it.row].name, 0.38f, barRight - barW - 16 - 56), 56, baseline, 0.38f, TextColor);
            MiniBar(barRight - barW, ry + 13, barW, it, goal); // full when enough, also when nothing counted asks for it
            if (!amount.empty())
                Text(amount, listW - 26, baseline, SmallText, GroupColor(it, goal), ALIGN_RIGHT);
        });
        ReserveDetail(app, items[app.cursor[1]], listW + 32, top, ScreenW - listW - 64);
    }

    // ---- The armor view of the Reserve (Y; 0.2.2, the list chosen by the user on 01/12 among three layouts): every piece
    // in groups by what can be done with it, and beside the list the selected piece: its next level, or where to get it.

    // The pieces in the list's order: the groups in the order of ArmorState, a set's pieces together within a group. X
    // keeps those never had or not carried.
    std::vector<const ArmorSource*> ArmorSourcesOf(const App& app, const ArmorPiece& p)
    {
        std::vector<const ArmorSource*> out;
        if (app.armorData)
            for (const ArmorSource& s : app.armorData->sources)
                if (s.piece == p.hash)
                    out.push_back(&s);
        return out;
    }

    // How a piece to get is got, for the order of its group: 0 for sale (or made at the Ancient Oven), 1 in a chest, 2
    // from a quest, 3 with an amiibo, 4 not known.
    int ArmorWay(const App& app, const ArmorPiece& p)
    {
        int way = 4;
        for (const ArmorSource* s : ArmorSourcesOf(app, p))
            way = std::min(way, s->kind == ArmorKind::Shop || s->kind == ArmorKind::Oven      ? 0
                              : s->kind == ArmorKind::Chest || s->kind == ArmorKind::Shrine  ? 1
                              : s->kind == ArmorKind::Quest || s->kind == ArmorKind::Dlc     ? 2
                              : s->kind == ArmorKind::Amiibo                                 ? 3
                                                                                             : 4);
        return way;
    }

    const char* ArmorWayTitle(int way)
    {
        static const char* titles[5] = {"For sale", "In a chest", "From a quest", "amiibo", "Not known"};
        return titles[std::max(0, std::min(way, 4))];
    }

    // The companion's Armor tab shows one group at a time, ZL/ZR changing it (0.2.3: the whole list was too long, said
    // the user; a list by group chosen over a grid on 02/12): the groups with pieces, in the order of ArmorState.
    std::vector<int> ArmorGroups(const App& app)
    {
        std::vector<int> groups;
        if (!app.armor)
            return groups;
        for (int s = 0; s < static_cast<int>(ArmorState::Count); s++)
            for (const ArmorPiece& p : app.armor->pieces)
                if (static_cast<int>(p.state) == s)
                {
                    groups.push_back(s);
                    break;
                }
        return groups;
    }

    // The group shown: the one chosen while it has pieces, else the first.
    int ArmorGroupOf(const App& app)
    {
        const std::vector<int> groups = ArmorGroups(app);
        if (groups.empty())
            return -1;
        return std::find(groups.begin(), groups.end(), app.armorGroup) != groups.end() ? app.armorGroup : groups[0];
    }

    // The pieces in the list's order. The companion: those of the group shown, a set's pieces together; the pieces to get
    // by how they are got. The BotW Compendium (the Reserve's view, Y): every group, X keeping those never had or not
    // carried.
    std::vector<int> ArmorRows(const App& app)
    {
        std::vector<int> rows;
        if (!app.armor)
            return rows;
#ifdef BOTW_COMPANION
        const int group = ArmorGroupOf(app);
        for (size_t i = 0; i < app.armor->pieces.size(); i++)
            if (group < 0 || static_cast<int>(app.armor->pieces[i].state) == group)
                rows.push_back(static_cast<int>(i));
        if (group == static_cast<int>(ArmorState::Missing) || group == static_cast<int>(ArmorState::NotCarried))
            std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) {
                return ArmorWay(app, app.armor->pieces[a]) < ArmorWay(app, app.armor->pieces[b]);
            });
#else
        for (int s = 0; s < static_cast<int>(ArmorState::Count); s++)
            for (size_t i = 0; i < app.armor->pieces.size(); i++)
            {
                const ArmorState st = app.armor->pieces[i].state;
                if (static_cast<int>(st) == s &&
                    (!app.armorMissingOnly || st == ArmorState::Missing || st == ArmorState::NotCarried))
                    rows.push_back(static_cast<int>(i));
            }
#endif
        return rows;
    }

    const char* ArmorStateTitle(ArmorState s)
    {
        switch (s)
        {
        case ArmorState::UpgradeNow: return "Upgrade now";
        case ArmorState::Short: return "Short of materials";
        case ArmorState::NeedsFairy: return "Needs another Great Fairy";
        case ArmorState::Missing: return "Missing";
        case ArmorState::NotCarried: return "Had, not carried";
        default: return "Complete";
        }
    }

    glm::vec3 ArmorStateColor(ArmorState s)
    {
        switch (s)
        {
        case ArmorState::UpgradeNow: return Good;
        case ArmorState::Short: return Warn;
        case ArmorState::Missing: return TextColor;
        case ArmorState::Complete: return Gold;
        default: return TextDim;
        }
    }

    // A star for each level above the first: gold up to the best level had, dim after. Returns the x after them.
    float ArmorStars(const ArmorPiece& p, float x, float baseline, float scale)
    {
        const std::string star = "\xE2\x98\x85";
        for (int k = 0; k < p.MaxStars(); k++)
            x = Text(star, x, baseline, scale, k < p.ever ? Gold : glm::vec3(0.36f, 0.34f, 0.30f)) + 1;
        return x;
    }

    float ArmorStarsWidth(const ArmorPiece& p, float scale)
    {
        return p.MaxStars() * (Width("\xE2\x98\x85", scale) + 1);
    }

    const ArmorPiece* SelectedArmor(const App& app)
    {
        const std::vector<int> rows = ArmorRows(app);
        if (rows.empty())
            return nullptr;
        return &app.armor->pieces[rows[std::max(0, std::min(app.cursor[4], static_cast<int>(rows.size()) - 1))]];
    }

    // A source the piece can be got from now: any for one never had; for one had and not carried, only a shop or the
    // Ancient Oven sell it again (a chest, a shrine or a quest gives it once: until 0.2.8 A went to an opened chest).
    bool SourceNow(const ArmorPiece& p, const ArmorSource& s)
    {
        return s.pointCount > 0 &&
               (p.state != ArmorState::NotCarried || s.kind == ArmorKind::Shop || s.kind == ArmorKind::Oven);
    }

    // Whether A has somewhere to go: a piece to get with a place on the map.
    bool ArmorOnMap(const App& app)
    {
        const ArmorPiece* p = SelectedArmor(app);
        if (!p || (p->state != ArmorState::Missing && p->state != ArmorState::NotCarried))
            return false;
        for (const ArmorSource* s : ArmorSourcesOf(app, *p))
            if (SourceNow(*p, *s))
                return true;
        return false;
    }

#ifdef BOTW_COMPANION
    // A: the map, at the place nearest Link where the piece is got (Map::ShowArmor picks it).
    void ArmorShowOnMap(const App& app)
    {
        const ArmorPiece* p = SelectedArmor(app);
        if (!ArmorOnMap(app))
            return;
        g_armorRequest = {NameOf(app, p->hash), Icons::ItemPath(p->levels[0]->name), {}, {}};
        for (const ArmorSource* s : ArmorSourcesOf(app, *p))
            for (int k = 0; SourceNow(*p, *s) && k < s->pointCount; k++)
            {
                g_armorRequest.points.push_back(glm::vec2(s->x[k], s->z[k]));
                g_armorRequest.texts.push_back(s->text);
            }
    }
#endif

    void ArmorDetail(const App& app, const ArmorPiece& p, float x, float top, float width)
    {
        float y = top;
        RoundRect(x, y, 104, 104, 12, CardColor);
        Icons::Item(p.levels[0]->name, x + 8, y + 8, 88, p.now < 0 ? glm::vec4(1.0f, 1.0f, 1.0f, 0.5f) : glm::vec4(1.0f));
        std::vector<std::string> nameLines = Wrap(NameOf(app, p.hash), 0.48f, width - 124);
        if (nameLines.size() > 2)
            nameLines.resize(2);
        float ny = y + 30;
        for (const std::string& line : nameLines)
        {
            Text(Fit(line, 0.48f, width - 124), x + 122, ny, 0.48f, TextColor);
            ny += 27;
        }
        static const char* slots[3] = {"Head", "Body", "Legs"};
        const char* effect = app.armorData ? app.armorData->Effect(p.hash) : "";
        Text(Fit(effect[0] ? std::string(slots[p.slot]) + " \xC2\xB7 " + effect : std::string(slots[p.slot]), SmallText,
                 width - 124),
             x + 122, ny - 1, SmallText, TextDim);
        if (p.MaxStars() > 0)
            ArmorStars(p, x + 122, ny + 32, 0.48f);
        y = std::max(y + 104, ny + 32) + 34;

        const std::string next = "\xE2\x98\x85" + std::to_string(p.now + 1);
        std::string state;
        switch (p.state)
        {
        case ArmorState::UpgradeNow: state = "Ready for " + next; break;
        case ArmorState::Short: state = next + ": short of materials"; break;
        case ArmorState::NeedsFairy: state = next + " needs another Great Fairy"; break;
        case ArmorState::Missing: state = "Missing"; break;
        case ArmorState::NotCarried: state = "Had, not carried now"; break;
        default: state = p.MaxStars() > 0 ? "All stars" : "No upgrades"; break;
        }
        Text(state, x, y, 0.42f, ArmorStateColor(p.state));
        if (p.sharesMaterials)
        {
            y += 26;
            Text("Shares materials with other ready pieces", x, y, SmallText, TextDim);
        }

        // A material: its picture, name and "have/need"
        const auto material = [&](uint32_t item, int32_t need) {
            const MaterialPlan* m = app.plan->Find(item);
            const int32_t have = m ? m->have : 0;
            Icons::Item(ActorName(app, item), x, y - 22, 26);
            Text(Fit(NameOf(app, item), 0.38f, width - 140), x + 38, y, 0.38f, TextColor);
            Text(Number(have) + "/" + Number(need), x + width, y, 0.38f, have >= need ? Good : Warn, ALIGN_RIGHT);
        };
        if (p.state == ArmorState::UpgradeNow || p.state == ArmorState::Short || p.state == ArmorState::NeedsFairy)
        {
            y += 14;
            const ArmorEntry& level = *p.levels[p.now + 1];
            for (int k = 0; k < level.ingredientCount && y + 46 < ScreenH - FooterH; k++)
            {
                if (app.reserve->FindArmor(level.ingredients[k]))
                    continue;
                y += 32;
                material(level.ingredients[k], level.amounts[k]);
            }
            return;
        }
        if (p.state != ArmorState::Missing && p.state != ArmorState::NotCarried)
            return;
        // Where it is got: who on a line, and the price; where on the next. The Ancient Oven also takes materials.
        bool oven = false;
        for (const ArmorSource* s : ArmorSourcesOf(app, p))
        {
            if (y + 58 > ScreenH - FooterH)
                break;
            oven = oven || s->kind == ArmorKind::Oven;
            const std::string text = s->text;
            const size_t dot = text.find(" \xC2\xB7 ");
            const std::string who = dot == std::string::npos ? text : text.substr(0, dot);
            const std::string where = dot == std::string::npos ? std::string() : text.substr(dot + 4);
            const int32_t price = s->kind == ArmorKind::Shop ? p.levels[0]->buyingPrice
                                : s->kind == ArmorKind::Oven ? p.levels[0]->creatingPrice : 0;
            const std::string priceText = price > 0 ? Number(price) : std::string();
            const float priceW = priceText.empty() ? 0.0f : Width(priceText, 0.38f) + 30;
            y += 32;
            RoundRect(x, y - 13, 8, 8, 4, glm::vec4(s->pointCount > 0 ? Accent : TextDim, 1.0f));
            Text(Fit(who, 0.38f, width - 22 - priceW - 10), x + 20, y, 0.38f, TextColor);
            if (!priceText.empty())
            {
                Text(priceText, x + width, y, 0.38f, Gold, ALIGN_RIGHT);
                Icons::Ui("rupee", x + width - priceW + 4, y - 19, 22);
            }
            if (!where.empty())
            {
                y += 22;
                Text(Fit(where, SmallText, width - 20), x + 20, y, SmallText, TextDim);
            }
        }
        const ArmorEntry& base = *p.levels[0];
        if (oven && base.ingredientCount > 0 && y + 70 < ScreenH - FooterH)
        {
            y += 38;
            Text("Made with", x, y, SmallText, TextDim);
            for (int k = 0; k < base.ingredientCount && y + 40 < ScreenH - FooterH; k++)
            {
                y += 30;
                material(base.ingredients[k], base.amounts[k]);
            }
        }
    }

    void ArmorTab(App& app)
    {
        const ArmorPlan& plan = *app.armor;
        Stat pieces = MakeStat("Pieces", std::to_string(plan.had), TextColor, "of " + std::to_string(plan.pieces.size()), 1.0f);
        pieces.bar = plan.pieces.empty() ? 0.0f : static_cast<float>(plan.had) / plan.pieces.size();
        Stat stars = MakeStat("Stars", std::to_string(plan.stars), Gold, "of " + std::to_string(plan.maxStars), 1.0f);
        stars.bar = plan.maxStars ? static_cast<float>(plan.stars) / plan.maxStars : 0.0f;
        const float top =
            StatCards({pieces, stars,
                       MakeStat("Upgrade now", std::to_string(plan.ready), plan.ready ? Good : TextDim,
                                plan.readyAtOnce < plan.ready ? "materials for " + std::to_string(plan.readyAtOnce)
                                                              : std::string(),
                                1.0f),
                       MakeStat("Great Fairies", std::to_string(app.plan->fairies), TextColor, "of 4", 0.7f)},
                      HeaderH + 14) +
            14;
        const float bottom = ScreenH - FooterH;
        float listTop = top;
#ifdef BOTW_COMPANION
        // The groups, a chip each, the one shown lit; ZL/ZR change it
        {
            static const char* chips[static_cast<int>(ArmorState::Count)] = {"Upgrade now", "Need materials", "Need a fairy",
                                                                             "Missing", "Not carried", "Complete"};
            const int shown = ArmorGroupOf(app);
            float x = 24;
            for (int g : ArmorGroups(app))
            {
                int n = 0;
                for (const ArmorPiece& p : plan.pieces)
                    n += static_cast<int>(p.state) == g;
                const std::string label = std::string(chips[g]) + "  " + std::to_string(n);
                const float w = Width(label, SmallText) + 24;
                RoundRect(x, top, w, 32, 16, g == shown ? SwitchStyle::Lift(0.16f) : CardColor);
                Text(label, x + 12, top + 22, SmallText, g == shown ? Gold : TextDim);
                x += w + 6;
            }
            listTop = top + 32 + 12;
        }
#endif
        const std::vector<int> rows = ArmorRows(app);
        if (rows.empty())
        {
            app.visible[4] = 0;
            Text(app.armorMissingOnly ? "Every piece is had and carried." : "No armor in cook-data.txt.", 28, listTop + 40,
                 0.40f, TextDim, ALIGN_LEFT, ScreenW - 56);
            return;
        }
        std::vector<int> groupOf;
        std::vector<GroupTitle> titles;
#ifdef BOTW_COMPANION
        // One group: its pieces with no title over them (the chip says it); those to get under how they are got.
        const int shown = ArmorGroupOf(app);
        const bool byWay = shown == static_cast<int>(ArmorState::Missing) || shown == static_cast<int>(ArmorState::NotCarried);
        int ways[5] = {};
        for (int i : rows)
        {
            const int g = byWay ? ArmorWay(app, plan.pieces[i]) : 0;
            ways[g]++;
            groupOf.push_back(g);
        }
        for (int w = 0; w < 5; w++)
            titles.push_back({byWay ? std::string(ArmorWayTitle(w)) + "   " + std::to_string(ways[w]) : std::string(), TextDim});
#else
        int counts[static_cast<int>(ArmorState::Count)] = {};
        for (int i : rows)
        {
            const int g = static_cast<int>(plan.pieces[i].state);
            counts[g]++;
            groupOf.push_back(g);
        }
        for (int g = 0; g < static_cast<int>(ArmorState::Count); g++)
            titles.push_back({std::string(ArmorStateTitle(static_cast<ArmorState>(g))) + "   " + std::to_string(counts[g]),
                              ArmorStateColor(static_cast<ArmorState>(g))});
#endif
        const float listW = ListWidth();
        GroupedList(app, 4, groupOf, titles, listTop, bottom, [&](int i, float ry) {
            const ArmorPiece& p = plan.pieces[rows[i]];
            const bool had = p.now >= 0;
            Icons::Item(p.levels[0]->name, 20, ry + 4, 26, had ? glm::vec4(1.0f) : glm::vec4(1.0f, 1.0f, 1.0f, 0.5f));
            const float starsW = p.MaxStars() > 0 ? ArmorStarsWidth(p, 0.34f) + 10 : 0.0f;
            Text(Fit(NameOf(app, p.hash), 0.38f, listW - 56 - 30 - starsW), 56, ry + 23, 0.38f, had ? TextColor : TextDim);
            if (p.MaxStars() > 0)
                ArmorStars(p, listW - 26 - starsW + 10, ry + 23, 0.34f);
        });
        ArmorDetail(app, plan.pieces[rows[app.cursor[4]]], listW + 32, listTop, ScreenW - listW - 64);
    }

    struct SellLine
    {
        int group = 0;           // 0 a pot, 1 sold as it is
        std::vector<Part> parts; // a pot's ingredients
        CookResult result;       // a pot's dish
        uint32_t rawItem = 0;
        int32_t rawCount = 0;
        int32_t price = 0; // each pot, or the raw sale
        int32_t raw = 0;   // a pot's ingredients sold as they are
        int count = 0;     // identical pots
    };

    // The pots that bring in the most, only the first ten (0.2.13, the user: "limitar o cook and sell para os top 10, ai
    // ele vai atualizando os tops": the next ones come up as the stock changes); then what sells as it is. Left out: the
    // monster parts no critter can cook (0.2.10, the user: "Tirar as partes da Sell"; they are worth more as elixirs)
    // and what the plan keeps, the prized critters and the Dishes tab's ingredients (0.2.11: "pode tirar o kept for
    // cooking").
    constexpr int SellTop = 10;
    std::vector<SellLine> SellLines(const App& app, int* cookLines = nullptr)
    {
        const SalePlan& s = *app.sale;
        std::vector<SellLine> lines;
        for (int i = 0; i < s.potCount; i++)
        {
            const SalePot& pot = s.pots[i];
            if (!lines.empty() && lines.back().price == pot.price && i > 0 &&
                memcmp(s.pots[i - 1].items, pot.items, sizeof(pot.items)) == 0)
            {
                lines.back().count++;
                continue;
            }
            SellLine l;
            l.parts = Parts(pot.items, pot.itemCount);
            l.result = Cook(*app.cook, pot.items, pot.itemCount);
            l.price = pot.price;
            l.raw = pot.rawPrice;
            l.count = 1;
            lines.push_back(l);
        }
        std::stable_sort(lines.begin(), lines.end(),
                         [](const SellLine& a, const SellLine& b) { return a.price * a.count > b.price * b.count; });
        if (cookLines)
            *cookLines = static_cast<int>(lines.size());
        if (lines.size() > static_cast<size_t>(SellTop))
            lines.resize(SellTop);
        std::vector<SellLine> raw;
        for (int i = 0; i < s.rawCount; i++)
        {
            SellLine l;
            l.group = 1;
            l.rawItem = s.raw[i].item;
            l.rawCount = s.raw[i].count;
            l.price = s.raw[i].price;
            raw.push_back(l);
        }
        lines.insert(lines.end(), raw.begin(), raw.end());
        return lines;
    }

    // The selected line: a pot's ingredients and picture, what cooking adds; or an item sold as it is.
    void SellDetail(const App& app, const SellLine& l, float x, float top, float width)
    {
        float y = top + 40;
        if (l.group == 0)
        {
            char name[96];
            DishName(*app.cook, l.result, name, sizeof(name));
            const std::string each = Number(l.price) + " each";
            const float eachW = Width(each, 0.46f);
            Text(Fit(name, 0.50f, width - eachW - 20), x, y, 0.50f, TextColor);
            Text(each, x + width, y, 0.46f, Gold, ALIGN_RIGHT);
            const float picture = 112.0f;
            Icons::Dish(DishPicture(app, l.result), x + width - picture, y + 16, picture);
            y += 42;
            for (const Part& part : l.parts)
            {
                Icons::Item(ActorName(app, part.item), x + 4, y - 22, 30);
                Text(Fit(std::to_string(part.count) + "x " + NameOf(app, part.item), 0.40f, width - picture - 64), x + 44, y,
                     0.40f, TextColor);
                y += 30;
            }
            y += 16;
            const float after = Text("Sold raw: " + Number(l.raw) + "   cooking adds ", x, y, 0.38f, TextDim);
            Text("+" + Number(l.price - l.raw), after, y, 0.38f, Good);
            y += 30;
            Text(l.count > 1 ? std::to_string(l.count) + " pots, " + Number(l.price * l.count) + " in all"
                             : std::string("One pot"),
                 x, y, 0.38f, TextColor);
            return;
        }
        Icons::Item(ActorName(app, l.rawItem), x, y - 33, 44);
        const std::string price = Number(l.price);
        Text(Fit(Number(l.rawCount) + "x " + NameOf(app, l.rawItem), 0.50f, width - 56 - Width(price, 0.46f) - 20), x + 56,
             y, 0.50f, TextColor);
        Text(price, x + width, y, 0.46f, Gold, ALIGN_RIGHT);
        Text("Sell as it is.", x, y + 50, 0.38f, TextDim);
    }

    void SellTab(App& app)
    {
        const SalePlan& s = *app.sale;
        int cookLines = 0;
        const std::vector<SellLine> lines = SellLines(app, &cookLines);
        // The cards add up what the list shows, the top pots and what sells as it is (0.2.13, the user: "Só o top 10").
        int32_t cooked = 0, cookedRaw = 0;
        int pots = 0;
        for (const SellLine& l : lines)
            if (l.group == 0)
            {
                cooked += l.price * l.count;
                cookedRaw += l.raw * l.count;
                pots += l.count;
            }
        // The pots are elixirs and, since 0.2.9, food; the pouch takes them a few at a time.
        const int32_t total = cooked + s.rawTotal;
        const int atATime = std::max(0, PouchDishes - app.dishes);
        const float top =
            StatCards({MakeStat("The list sells for", Number(total), Gold,
                                Number(app.plan->rupees + total) + " with your " + Number(app.plan->rupees), 3.7f),
                       MakeStat("Cooked, " + Number(pots) + " pots", Number(cooked), TextColor,
                                pots > atATime ? Number(atATime) + " at a time" : "raw " + Number(cookedRaw),
                                2.0f),
                       MakeStat("Other", Number(s.rawTotal), TextColor, std::string(), 0.75f)},
                      HeaderH + 14) +
            14;
        const float bottom = ScreenH - FooterH;
        if (lines.empty())
        {
            app.visible[2] = 0;
            Text("Nothing free to sell.", 28, top + 40, 0.40f, TextDim);
            return;
        }
        int counts[2] = {0, 0};
        std::vector<int> groupOf;
        for (const SellLine& l : lines)
        {
            counts[l.group]++;
            groupOf.push_back(l.group);
        }
        const std::string cookCount = cookLines > counts[0]
                                          ? std::to_string(counts[0]) + " of " + std::to_string(cookLines)
                                          : std::to_string(counts[0]);
        const std::vector<GroupTitle> titles = {{"Cook and sell   " + cookCount, Gold},
                                                {"Sell as it is   " + std::to_string(counts[1]), TextDim}};
        const float listW = ListWidth();
        GroupedList(app, 2, groupOf, titles, top, bottom, [&](int i, float ry) {
            const SellLine& l = lines[i];
            const float baseline = ry + 23;
            std::string name, amount;
            glm::vec3 color = Gold;
            if (l.group == 0)
            {
                Icons::Dish(DishPicture(app, l.result), 18, ry + 2, 30);
                char dish[96];
                DishName(*app.cook, l.result, dish, sizeof(dish));
                name = dish;
                amount = Number(l.price * l.count);
            }
            else
            {
                Icons::Item(ActorName(app, l.rawItem), 20, ry + 4, 26);
                name = Number(l.rawCount) + "x " + NameOf(app, l.rawItem);
                amount = Number(l.price);
            }
            const std::string times = l.group == 0 && l.count > 1 ? "x" + std::to_string(l.count) : std::string();
            const float amountW = Width(amount, 0.38f);
            const float timesW = times.empty() ? 0.0f : Width(times, SmallText) + 10;
            const float after = Text(Fit(name, 0.38f, listW - 56 - amountW - timesW - 44), 56, baseline, 0.38f, TextColor);
            if (!times.empty())
                Text(times, after + 10, baseline, SmallText, TextDim);
            Text(amount, listW - 26, baseline, 0.38f, color, ALIGN_RIGHT);
        });
        SellDetail(app, lines[app.cursor[2]], listW + 32, top, ScreenW - listW - 64);
    }

#ifdef BOTW_COMPANION
    const char* const ExpGroupNames[ExpGroups] = {"Available", "Blood Moon", "Quest", "Higher level", "Missed", "Complete"};
    // A dot for each group; quiet, for the points in gold to stay the brightest of the tab
    const glm::vec3 ExpGroupColors[ExpGroups] = {glm::vec3(0.50f, 0.64f, 0.52f), glm::vec3(0.74f, 0.40f, 0.38f),
                                                 glm::vec3(0.47f, 0.58f, 0.78f), glm::vec3(0.80f, 0.60f, 0.38f),
                                                 glm::vec3(0.62f, 0.50f, 0.72f), glm::vec3(0.45f, 0.44f, 0.42f)};

    // Each enemy to its group, keeping the order of the points in it.
    void ExpSort(App& app)
    {
        for (LevelRow& row : app.levelRows)
        {
            row.level = 0.0f;
            row.group = LevelRowDone(*app.level, *app.levelPlan, row.index)
                            ? static_cast<int>(ExpDone)
                            : static_cast<int>(MiniBosses::StatusOf(app.level->flags[row.index].actor, row.level));
        }
        std::stable_sort(app.levelRows.begin(), app.levelRows.end(),
                         [](const LevelRow& a, const LevelRow& b) { return a.group < b.group; });
    }
#endif

    // The groups with enemies in them
    std::vector<int> ExpGroupsOf(const App& app)
    {
        std::vector<int> groups;
        for (int g = 0; g < ExpGroups; g++)
            if (std::any_of(app.levelRows.begin(), app.levelRows.end(), [&](const LevelRow& r) { return r.group == g; }))
                groups.push_back(g);
        return groups;
    }

    // The group shown: the one chosen while it has enemies, else the first.
    int ExpGroupOf(const App& app)
    {
        const std::vector<int> groups = ExpGroupsOf(app);
        if (groups.empty())
            return 0;
        return std::find(groups.begin(), groups.end(), app.expGroup) != groups.end() ? app.expGroup : groups[0];
    }

    // The tiles on the tab, by their place in levelRows
    std::vector<int> ExpRows(const App& app)
    {
        std::vector<int> rows;
#ifdef BOTW_COMPANION
        const int shown = ExpGroupOf(app);
#else
        const int shown = -1;
#endif
        for (int i = 0; i < static_cast<int>(app.levelRows.size()); i++)
            if (shown < 0 || app.levelRows[i].group == shown)
                rows.push_back(i);
        return rows;
    }

    // The hidden level: the points and the two levels in cards, each family's rank in a small card, and the enemies
    // counted in tiles, a dot for each kill that counts.
    void ExpTab(App& app)
    {
        app.visible[3] = 0;
        app.gridColumns = 0;
        if (!app.level)
        {
            Text("This cook-data.txt has no level tables: make it again with the current gen_cook_data.py.", 28,
                 HeaderH + 60, 0.40f, Warn, ALIGN_LEFT, ScreenW - 56);
            return;
        }
#ifdef BOTW_COMPANION
        if (app.expStale)
            ExpSort(app);
        app.expStale = false;
#endif
        const LevelData& d = *app.level;
        const LevelPlan& p = *app.levelPlan;
        char buf[64];
        Stat points = MakeStat("Points, " + std::to_string(p.defeatedKinds) + " of " + std::to_string(p.kinds) +
                                   " enemies",
                               Number(static_cast<int32_t>(p.points)), Gold, std::string(), 2.4f);
        points.bar = p.maxPoints > 0 ? p.points / p.maxPoints : 0.0f;
        points.note = "of " + Number(static_cast<int32_t>(p.maxPoints));
        snprintf(buf, sizeof(buf), "%.1f", p.enemyLevel);
        const std::string enemy = buf;
        snprintf(buf, sizeof(buf), "%.1f", p.weaponLevel);
        float y = StatCards({points, MakeStat("Enemy level", enemy, TextColor, std::string(), 1.0f),
                             MakeStat("Weapon level", buf, TextColor, std::string(), 1.0f)},
                            HeaderH + 14) +
                  12;

        // Families: the rank at the enemy level, and the way to the next one.
        const float left = 24.0f, gap = 10.0f, famH = 60.0f;
        const int families = std::max(1, d.speciesCount);
        const float famW = (ScreenW - 2 * left - gap * (families - 1)) / families;
        for (int s = 0; s < d.speciesCount; s++)
        {
            const Species& sp = d.species[s];
            const SpeciesState& st = p.species[s];
            const float fx = left + s * (famW + gap);
            RoundRect(fx, y, famW, famH, 10, CardColor);
            const std::string actor = RankActor(sp, std::max(0, st.current), !app.loaded.normalMode);
            Icons::Enemy(actor.c_str(), fx + 8, y + 8, 44);
            const std::string name = st.current < 0 ? "No rank yet"
                                     : actor == "Enemy_Assassin_Shooter_Junior" ? "Yiga Footsoldier" // not in the data
                                                                                 : NameOf(app, Crc32(actor.c_str()));
            // The longest names a little smaller, before they are cut ("Yiga Footsoldier")
            const float nameRoom = famW - 66;
            const float nameScale = std::max(SmallText * 0.80f, std::min(SmallText, SmallText * nameRoom / std::max(1.0f, Width(name, SmallText))));
            Text(Fit(name, nameScale, nameRoom + 1), fx + 60, y + 22, nameScale, st.current >= 0 ? TextColor : TextDim);
            if (st.current + 1 < sp.rankCount)
            {
                const float from = st.current > 0 ? sp.ranks[st.current - 1].value : 0.0f;
                const float to = sp.ranks[std::max(0, st.current)].value;
                const float f = to > from ? (p.enemyLevel - from) / (to - from) : 0.0f;
                const float bw = famW - 76;
                RoundRect(fx + 60, y + 30, bw, 6, 3, TrackColor);
                if (f > 0.0f)
                    RoundRect(fx + 60, y + 30, std::max(6.0f, bw * std::min(1.0f, f)), 6, 3, glm::vec4(Gold, 1.0f));
                snprintf(buf, sizeof(buf), "next at %.0f", to);
                Text(Fit(buf, SmallText, famW - 68), fx + 60, y + 52, SmallText, TextDim);
            }
            else
                Text("top rank", fx + 60, y + 46, SmallText, Good);
        }
        y += famH + 10;

        const int cols = 4;
        app.gridColumns = cols;
#ifdef BOTW_COMPANION
        // The groups, a chip each, the one shown lit; ZL/ZR change it, as on the Armor tab
        {
            const int shown = ExpGroupOf(app);
            float x = left;
            y = std::floor(y); // the round ends need it
            for (int g : ExpGroupsOf(app))
            {
                int n = 0;
                for (const LevelRow& row : app.levelRows)
                    n += row.group == g;
                const std::string label = std::string(ExpGroupNames[g]) + "  " + std::to_string(n);
                const float w = Width(label, SmallText) + 42;
                RoundRect(x, y, w, 32, 16, g == shown ? SwitchStyle::Lift(0.16f) : CardColor);
                RoundRect(x + 13, y + 11, 10, 10, 5, glm::vec4(ExpGroupColors[g], 1.0f));
                Text(label, x + 30, y + 22, SmallText, g == shown ? Gold : TextDim);
                x += w + 6;
            }
            y += 32 + 8;
        }
#endif

        // The enemies, four to a line, in the order of the points they give.
        const std::vector<int> shownRows = ExpRows(app);
        const int rows = static_cast<int>(shownRows.size());
        const float tileW = (ScreenW - 2 * left - gap * (cols - 1)) / cols, tileH = 62.0f, step = tileH + 6;
        if (rows == 0)
            return;
        const int tileRows = (rows + cols - 1) / cols;
        const int visibleRows = std::max(1, static_cast<int>((ScreenH - FooterH - 6 - y + 6) / step));
        int& cursor = app.cursor[3];
        int& scroll = app.scroll[3];
        cursor = std::max(0, std::min(cursor, rows - 1));
        int cursorRow = cursor / cols;
        KeepInView(cursorRow, scroll, tileRows, visibleRows);
        for (int r = scroll; r < tileRows && r < scroll + visibleRows; r++)
            for (int c = 0; c < cols; c++)
            {
                const int i = r * cols + c;
                if (i >= rows)
                    break;
                const LevelRow& row = app.levelRows[shownRows[i]];
                const LevelFlag& f = d.flags[row.index];
                const LevelFlagState& fs = p.flags[row.index];
                const bool done = LevelRowDone(d, p, row.index);
                const float tx = left + c * (tileW + gap), ty = y + (r - scroll) * step;
                if (i == cursor)
                    SelectedRow(tx, ty, tileW, tileH, 10, Background);
                else
                    RoundRect(tx, ty, tileW, tileH, 10, done ? SwitchStyle::Lift(0.02f) : CardColor);
                Icons::Enemy(f.actor, tx + 10, ty + 9, 44);
                Text(Fit(NameOf(app, Crc32(f.actor)), SmallText, tileW - 76), tx + 64, ty + 20, SmallText,
                     done || row.group == ExpGone ? TextDim : TextColor);
                // A dot for each kill that can count (10 for most enemies), filled for those done.
                const int slots = f.max > 0 ? std::min<int32_t>(f.max, 10) : 10;
                for (int k = 0; k < slots; k++)
                    RoundRect(tx + 64 + k * 13, ty + 27, 9, 9, 4.5f,
                              k < fs.kills ? glm::vec4(done ? TextDim : Gold, 1.0f) : TrackColor);
                if (row.group == ExpLevel)
                    snprintf(buf, sizeof(buf), "after level %.0f", row.level);
                else
                    snprintf(buf, sizeof(buf), "%g each", f.point);
                const float after = Text(Number(static_cast<int32_t>(fs.total)), tx + 64, ty + 54, SmallText,
                                         fs.kills > 0 && !done ? Gold : TextDim);
                Text(buf, after + 10, ty + 54, SmallText, TextDim);
            }
        ScrollBar(y, visibleRows * step - 6, tileRows, visibleRows, scroll);
    }

#ifdef BOTW_COMPANION
    // The actor of the enemy selected on EXP
    std::string ExpSelected(const App& app)
    {
        const std::vector<int> rows = ExpRows(app);
        const int i = app.cursor[3];
        return app.level && i >= 0 && i < static_cast<int>(rows.size())
                   ? app.level->flags[app.levelRows[rows[i]].index].actor : "";
    }

    // Whether the enemy selected has a place on the map now
    bool ExpOnMap(const App& app)
    {
        return MiniBosses::Has(ExpSelected(app));
    }

    // A: the map, with the nearest of the enemy selected in the middle and the others of EXP by ZL and ZR, in the
    // order of the tiles; or why there is none (0.2.18)
    void ExpShowOnMap(const App& app)
    {
        const std::string selected = ExpSelected(app);
        if (selected.empty())
            return;
        if (!MiniBosses::Has(selected))
        {
            g_bossRequest = CompendiumSection::BossRequest();
            bool once = false; // a boss of the story, fought as many times as it counts
            int kills = 0;
            for (const LevelRow& row : app.levelRows)
            {
                if (selected == app.level->flags[row.index].actor)
                    kills = static_cast<int>(app.levelPlan->flags[row.index].kills);
                once = once || (selected == app.level->flags[row.index].actor && app.level->flags[row.index].max <= 2 &&
                                LevelRowDone(*app.level, *app.levelPlan, row.index));
            }
            g_bossRequest.none = std::string(NameOf(app, Crc32(selected.c_str()))) + ": " +
                                 (once ? "already defeated" : MiniBosses::WhyNone(selected, kills));
            return;
        }
        CompendiumSection::BossRequest request;
        for (const LevelRow& row : app.levelRows)
        {
            const LevelFlag& f = app.level->flags[row.index];
            if (!MiniBosses::Has(f.actor))
                continue;
            if (selected == f.actor)
                request.first = static_cast<int>(request.bosses.size());
            request.bosses.push_back({f.actor, NameOf(app, Crc32(f.actor)),
                                      std::to_string(app.levelPlan->flags[row.index].kills) + "/" + std::to_string(f.max),
                                      Icons::EnemyPath(f.actor)});
        }
        g_bossRequest = request;
    }
#endif

    // In the middle of the tab, as the map's notices: what happened, and under it (after a line break) what to do.
    void Message(const std::string& text)
    {
        const size_t end = text.find('\n');
        Text(text.substr(0, end), ScreenW / 2, 338, 0.56f, TextColor, ALIGN_CENTER);
        if (end != std::string::npos)
            Text(text.substr(end + 1), ScreenW / 2, 384, 0.42f, TextDim, ALIGN_CENTER);
    }

    int RowCount(const App& app)
    {
        switch (app.tab)
        {
        case 0: return static_cast<int>(app.goals.size());
        case 1: return app.armorView ? static_cast<int>(ArmorRows(app).size()) : static_cast<int>(app.rows.size());
        case 4: return static_cast<int>(ArmorRows(app).size());
        case 2: return static_cast<int>(SellLines(app).size());
        default: return static_cast<int>(ExpRows(app).size());
        }
    }
}

// The work of one frame, shared by main() (the BotW Compendium) and by the BotW Companion (CompendiumSection).
namespace
{
    struct Runtime
    {
        App app;
        bool ok = false;
        int frame = 0; // frames drawn with a tab: the first says the save is being read
        int heldFrames = 0;
        bool reloadPending = false; // the BotW Companion's "-": read again when a tab is shown
    };

    std::unique_ptr<Runtime> s_run;
    std::unique_ptr<Font> s_font; // the BotW Compendium's own; the BotW Companion's tabs draw with the map's
    std::unique_ptr<ShapeBatch> s_shapes;

    // `shared`: a font already loaded (the map's), or null to load one.
    void StartDrawing(Font* shared)
    {
        g_projection = glm::ortho(0.0f, ScreenW, 0.0f, ScreenH, -1.0f, 1.0f);
        if (shared)
            g_font = shared;
        else
        {
            s_font.reset(new Font());
            if (s_font->LoadSystem() != 1) // the console's own font: nothing in romfs
                Log("Font failed to load");
            s_font->m_ProjectionMatrix = &g_projection;
            s_font->m_ViewMatrix = &g_identity;
            g_font = s_font.get();
        }
        s_shapes.reset(new ShapeBatch());
        g_shapes = s_shapes.get();
        Icons::Init();
        s_run.reset(new Runtime());
    }

    void StopDrawing()
    {
        Icons::Destroy();
        s_run.reset();
        s_shapes.reset();
        g_shapes = nullptr;
        if (s_font)
            s_font->Destroy();
        s_font.reset();
        g_font = nullptr;
    }

    // The buttons of one frame on the tabs. `changeTabs`: L/R and ZL/ZR change the tab (the BotW Compendium; in the
    // companion L and R change the section, outside).
    void TabInput(Runtime& r, u64 down, u64 held, bool changeTabs)
    {
        App& app = r.app;
        if (app.loading || !r.ok)
            return;
        if (changeTabs && (down & (HidNpadButton_R | HidNpadButton_ZR)))
            app.tab = (app.tab + 1) % 4;
        if (changeTabs && (down & (HidNpadButton_L | HidNpadButton_ZL)))
            app.tab = (app.tab + 3) % 4;
        // Up/Down on the d-pad or a stick, repeating while held; Left/Right a page at a time on the long lists.
        const u64 vertical = HidNpadButton_AnyUp | HidNpadButton_AnyDown;
        const u64 horizontal = HidNpadButton_AnyLeft | HidNpadButton_AnyRight;
        int move = 0;
        bool paged = false;
        if (held & (vertical | horizontal))
        {
            r.heldFrames++;
            const bool repeat = r.heldFrames > 18 && r.heldFrames % 4 == 0;
            if ((down & HidNpadButton_AnyDown) || (repeat && (held & HidNpadButton_AnyDown)))
                move = 1;
            if ((down & HidNpadButton_AnyUp) || (repeat && (held & HidNpadButton_AnyUp)))
                move = -1;
            // Not while a stick is also pushed up or down: a diagonal is not a page.
            if (!(held & vertical) && HasPages(app))
            {
                const bool pageRepeat = r.heldFrames > 18 && r.heldFrames % 12 == 0;
                const int page = std::max(1, app.visible[ListOf(app)] - 1);
                if ((down & HidNpadButton_AnyRight) || (pageRepeat && (held & HidNpadButton_AnyRight)))
                    move = page;
                if ((down & HidNpadButton_AnyLeft) || (pageRepeat && (held & HidNpadButton_AnyLeft)))
                    move = -page;
                paged = move != 0;
            }
            if (app.tab == 3 && app.gridColumns > 0)
            {
                move = 0;
                paged = false;
                if ((down & HidNpadButton_AnyDown) || (repeat && (held & HidNpadButton_AnyDown)))
                    move = app.gridColumns;
                if ((down & HidNpadButton_AnyUp) || (repeat && (held & HidNpadButton_AnyUp)))
                    move = -app.gridColumns;
                if ((down & HidNpadButton_AnyRight) || (repeat && (held & HidNpadButton_AnyRight)))
                    move = 1;
                if ((down & HidNpadButton_AnyLeft) || (repeat && (held & HidNpadButton_AnyLeft)))
                    move = -1;
            }
        }
        else
            r.heldFrames = 0;
        const int rows = RowCount(app);
        const int effectBefore = app.cursor[0];
        if (move && rows > 0)
        {
            // A page moves the window with the cursor (the list keeps both inside when it draws).
            const int list = ListOf(app);
            if (paged)
                app.scroll[list] += move;
            app.cursor[list] = std::max(0, std::min(rows - 1, app.cursor[list] + move));
        }
        // With room for one dish, A shows the other (the cheapest as strong, or the yellow-heart dish), when there is
        // one; each effect opens on its best dish (until 0.2.8 one A left every effect on the second, the weaker).
        if (app.tab == 0 && app.cursor[0] != effectBefore)
            app.dishPage = 0;
        if ((down & HidNpadButton_A) && app.tab == 0 && !DishToggleHint(app).empty())
            app.dishPage = (app.dishPage + 1) % (app.goals[app.cursor[0]].kind == GoalKind::New ? NewDishPages(app) : 2);
        // X and Y change what counts as free: the dishes and the sale are computed again, after a frame that says so.
#ifdef BOTW_COMPANION
        // The Armor tab (0.2.3): ZL/ZR change the group shown; A shows on the map where the selected piece is got.
        if (app.tab == 4 && app.armor && (down & (HidNpadButton_ZL | HidNpadButton_ZR)))
        {
            const std::vector<int> groups = ArmorGroups(app);
            const int n = static_cast<int>(groups.size());
            const int at = static_cast<int>(std::find(groups.begin(), groups.end(), ArmorGroupOf(app)) - groups.begin());
            if (n > 0)
                app.armorGroup = groups[((at + ((down & HidNpadButton_ZR) ? 1 : -1)) % n + n) % n];
            app.cursor[4] = app.scroll[4] = 0;
        }
        if ((down & HidNpadButton_A) && app.tab == 4)
            ArmorShowOnMap(app);
        if ((down & HidNpadButton_A) && app.tab == 1 && app.plan)
            ReserveShowOnMap(app); // 0.2.15
        if ((down & HidNpadButton_Y) && app.tab == 1 && app.plan)
            g_areasRequest = ReserveMissing(app); // 0.2.16
        if ((down & HidNpadButton_A) && app.tab == 3)
            ExpShowOnMap(app);
        if (app.tab == 3 && app.level && (down & (HidNpadButton_ZL | HidNpadButton_ZR)))
        {
            const std::vector<int> groups = ExpGroupsOf(app);
            const int n = static_cast<int>(groups.size());
            const int at = static_cast<int>(std::find(groups.begin(), groups.end(), ExpGroupOf(app)) - groups.begin());
            if (n > 1)
            {
                app.expGroup = groups[((at + ((down & HidNpadButton_ZR) ? 1 : -1)) % n + n) % n];
                app.cursor[3] = app.scroll[3] = 0;
            }
        }
        if ((down & HidNpadButton_X) && app.tab != 3 && app.tab != 4 && app.tab != 2)
        {
#else
        // The Reserve: Y between the materials and the armor; there X keeps only what is missing.
        if ((down & HidNpadButton_Y) && app.tab == 1 && app.armor)
            app.armorView = !app.armorView;
        if ((down & HidNpadButton_X) && app.tab == 1 && app.armorView)
        {
            app.armorMissingOnly = !app.armorMissingOnly;
            app.cursor[4] = app.scroll[4] = 0;
        }
        else if ((down & HidNpadButton_X) && app.tab != 3 && app.tab != 2)
        {
#endif
            app.countHidden = !app.countHidden;
            app.computing = true;
        }
        if ((down & HidNpadButton_Y) && app.tab == 0)
        {
            app.wholePouch = !app.wholePouch;
            app.computing = true;
        }
        if ((down & HidNpadButton_Y) && app.tab == 2 && app.prizedFree > 0)
        {
            app.sellPrized = !app.sellPrized;
            app.computing = true;
        }
    }

#ifdef BOTW_COMPANION
    // The map's toast over a tab (0.2.8; until then it waited for the map), as the map draws it, in the tabs' units:
    // drawn after the tab, over its icons too.
    void DrawToast()
    {
        if (g_toast.empty())
            return;
        const float scale = SmallText, h = 34.0f;
        const std::string text = Fit(g_toast, scale, ScreenW - 120);
        const float w = Width(text, scale) + 52.0f;
        const float x = (ScreenW - w) * 0.5f, top = ScreenH - FooterH - 13.0f - h;
        g_font->BeginBatch();
        RoundRect(x, top, w, h, h * 0.5f, glm::vec4(0.02f, 0.03f, 0.04f, 0.92f));
        g_shapes->AddCircle(glm::vec2(x + 20.0f, ScreenH - top - h * 0.5f), 4.6f,
                            glm::vec4(g_toastWarning ? Warn : Good, 1.0f));
        Text(text, x + 32.0f, top + h * 0.5f + SwitchStyle::CapHeight(*g_font, scale) * 0.5f, scale, TextColor);
        g_shapes->Render(g_projection);
        g_font->RenderBatch();
    }
#endif

    // One frame drawn: the header, and with `content` the tab (or what is going on) and the footer. Shapes, icons and
    // text all go into queues: the shapes are drawn first, then the icons, then the text.
    void TabFrame(Runtime& r, bool content)
    {
        App& app = r.app;
        g_font->BeginBatch();
        Header(app);
        if (content)
        {
            if (app.loading)
                Message("Reading the save...");
            else if (!r.ok)
                Message(app.error);
            else if (app.tab == 0)
                DishesTab(app);
            else if ((app.tab == 4 || (app.tab == 1 && app.armorView)) && app.armor)
                ArmorTab(app);
            else if (app.tab == 1)
                ReserveTab(app);
            else if (app.tab == 2)
                SellTab(app);
            else
                ExpTab(app);
            // After the tab: the hints depend on how many rows its list shows.
            Footer(app);
        }
        g_shapes->Render(g_projection);
        Icons::Flush(g_projection, ScreenH);
        g_font->RenderBatch();
#ifdef BOTW_COMPANION
        if (content)
            DrawToast();
        g_toast.clear();
#endif
    }

#ifdef BOTW_COMPANION
    // The BotW Companion's "-", when a tab is shown (after the map has read the game again): the very same save keeps
    // the tabs as they are, with nothing cooked again (with the Album open the game stands still, 27/11); a changed one
    // is read and cooked again, keeping the options and where the lists were.
    void ReloadIfChanged(Runtime& r)
    {
        r.reloadPending = false;
        if (r.app.loading)
            return; // not read yet: it will be, now
#ifdef COMPANION_FORCE_RELOAD
        const bool compare = false; // the simulator's check of the other path: every save is another
#else
        const bool compare = r.ok;
#endif
        if (compare)
        {
            const SaveSource::Loaded now = SaveSource::Load();
            if (now.kind == r.app.loaded.kind && now.saveTime == r.app.loaded.saveTime && now.bytes == r.app.loaded.bytes)
            {
                Log("Compendium: the same save, nothing cooked again");
                Measure::Step("read again: the same save");
                return;
            }
        }
        App fresh;
        fresh.tab = r.app.tab;
        fresh.countHidden = r.app.countHidden;
        fresh.wholePouch = r.app.wholePouch;
        fresh.sellPrized = r.app.sellPrized;
        fresh.armorView = r.app.armorView;
        fresh.armorMissingOnly = r.app.armorMissingOnly;
        fresh.armorGroup = r.app.armorGroup;
        fresh.expGroup = r.app.expGroup;
        for (int t = 0; t < 5; t++)
        {
            fresh.cursor[t] = r.app.cursor[t];
            fresh.scroll[t] = r.app.scroll[t];
        }
        r.app = std::move(fresh);
        r.ok = false;
        r.frame = 0; // the next frame says the save is being read, the one after reads it
        Log("Compendium: another save, read and cooked again");
    }
#endif

    // After the frame is on the screen: the save read (on the frame after the one that says so), or the dishes cooked
    // again.
    void AfterTabFrame(Runtime& r, bool content)
    {
#ifdef BOTW_COMPANION
        if (content && r.reloadPending)
            ReloadIfChanged(r);
#endif
        App& app = r.app;
        if (content && app.loading && r.frame > 0)
        {
            r.ok = Load(app);
            app.loading = false;
            if (!r.ok)
            {
                if (app.error.empty())
                    app.error = "The save could not be read";
                Log("Load failed:", app.error);
            }
        }
        else if (app.computing)
        {
            Compute(app);
            app.computing = false;
            Measure::Step(app.evaluated > 0 ? "cooking again (" + std::to_string(app.evaluated) + " combinations)"
                                            : std::string("cooking again: a stock cooked before, only the sale"));
        }
        if (content)
            r.frame++;
        g_frame++;
    }
}

#ifdef BOTW_COMPANION
void CompendiumSection::Init(Font& font)
{
    g_section = 0;
    StartDrawing(&font); // until 0.2.11 the tabs loaded the same font again (+75 ms on the console)
    Measure::Step("Compendium: icons ready");
}

void CompendiumSection::Destroy()
{
    StopDrawing();
}

namespace
{
    // The tab of each section: the Armor tab (4, 0.2.3) is shown before the Reserve (0.2.9, asked by the user; it was
    // after it).
    int SectionTab(int section)
    {
        static const int tabs[CompendiumSection::Sections] = {0, 0, 4, 1, 2, 3};
        return tabs[std::max(0, std::min(section, CompendiumSection::Sections - 1))];
    }
}

int CompendiumSection::Switch(int section, u64 down)
{
    if (down & HidNpadButton_R)
        section = (section + 1) % Sections;
    if (down & HidNpadButton_L)
        section = (section + Sections - 1) % Sections;
    return section;
}

void CompendiumSection::Frame(int section, u64 down, u64 held, const std::string& mapSource,
                              const std::string& mapSourceBrief, const glm::vec3& mapDot, bool mapHasDot)
{
    g_section = section;
    g_mapSource = mapSource;
    g_mapSourceBrief = mapSourceBrief;
    g_mapDot = mapDot;
    g_mapHasDot = mapHasDot;
    Runtime& r = *s_run;
    const bool content = section > 0;
    static int lastSection = 0;
    if (section != lastSection)
        r.app.expStale = true; // the map may have read the game again, or a mini-boss was marked there
    lastSection = section;
    if (content)
    {
        r.app.tab = SectionTab(section);
        TabInput(r, down, held, false);
    }
    // The map's font on the tabs' canvas for this frame (their zoom is not the map panels'), then back as it was
    glm::mat4* const projection = g_font->m_ProjectionMatrix;
    glm::mat4* const view = g_font->m_ViewMatrix;
    g_font->m_ProjectionMatrix = &g_projection;
    g_font->m_ViewMatrix = &g_identity;
    TabFrame(r, content);
    g_font->m_ProjectionMatrix = projection;
    g_font->m_ViewMatrix = view;
}

void CompendiumSection::Toast(const std::string& text, bool warning)
{
    g_toast = text;
    g_toastWarning = warning;
}

void CompendiumSection::AfterFrame(int section)
{
    AfterTabFrame(*s_run, section > 0);
}

void CompendiumSection::Reload(int section)
{
    // Read when a tab is shown, after the map has read the game again (on a tab, at the end of this very frame):
    // nothing changes when it is the same save (ReloadIfChanged).
    (void)section;
    s_run->reloadPending = true;
    Log("Compendium: read again");
}

float CompendiumSection::HeaderHeight()
{
    return (HeaderH + 1.0f) * Zoom;
}

bool CompendiumSection::TakeArmorRequest(ArmorRequest& request)
{
    if (g_armorRequest.points.empty())
        return false;
    request = g_armorRequest;
    g_armorRequest = ArmorRequest();
    return true;
}

bool CompendiumSection::TakeBossRequest(BossRequest& request)
{
    if (g_bossRequest.bosses.empty() && g_bossRequest.none.empty())
        return false;
    request = g_bossRequest;
    g_bossRequest = BossRequest();
    return true;
}

bool CompendiumSection::TakeMaterialRequest(MaterialRequest& request)
{
    if (g_materialRequest.item == 0)
        return false;
    request = g_materialRequest;
    g_materialRequest = MaterialRequest();
    return true;
}

bool CompendiumSection::TakeAreasRequest(std::vector<MaterialRequest>& materials)
{
    if (g_areasRequest.empty())
        return false;
    materials.swap(g_areasRequest);
    g_areasRequest.clear();
    return true;
}
#else
int main()
{
    LogInit();
    Measure::Start();
    Log("START: botw-compendium");
    appletLockExit();
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    if (!initEgl(nwindowGetDefault()))
    {
        Log("EGL failed");
        appletUnlockExit();
        return 1;
    }
    gladLoadGL();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    StartDrawing(nullptr);
    Measure::Step("EGL, font and icons ready");

    Runtime& r = *s_run;
    while (appletMainLoop())
    {
        padUpdate(&pad);
        const u64 down = padGetButtonsDown(&pad);
        const u64 held = padGetButtons(&pad);
        if (down & HidNpadButton_Plus)
            break;
        TabInput(r, down, held, true);
        glClearColor(Background.r, Background.g, Background.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        TabFrame(r, true);
        eglSwapBuffers(s_display, s_surface);
        AfterTabFrame(r, true);
    }

    Measure::Step("exit");
    Log("SHUTDOWN");
    StopDrawing();
    deinitEgl();
    appletUnlockExit();
    return 0;
}
#endif
