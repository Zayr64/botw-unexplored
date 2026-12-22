#ifdef BOTW_COMPANION
#include "MaterialLayer.h"

#include <algorithm>
#include <cmath>
#include <unistd.h>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>

#include "Graphics/LineRenderer.h"
#include "Graphics/Quad.h"
#include "Graphics/ShapeBatch.h"
#include "HinoxWeapons.h"
#include "Map.h"
#include "MapObject.hpp"
#include "MaterialAreas.h"
#include "MaterialPlaces.h"
#include "ObjectTypes.h"
#include "SavefileIO.h"
#include "SwitchStyle.h"
#include "Ui.h"

namespace Data
{
    struct MaterialIcon {};
}

namespace
{
    constexpr float UnitsPerMetre = 0.25f;  // the map's
    constexpr float ClusterPixels = 54.0f;  // places nearer than this on the screen are one mark
    constexpr float DiscRadius = 21.0f, IconPixels = 34.0f;
    constexpr float AreaZoom = 2.0f;        // the whole circle of an area, between the header and the footer
    constexpr float AreaMarksMost = 45.0f;  // marks in an area at that zoom
    constexpr int MaxIcons = 2200;          // more than any group has (the map says 2,089)

    using Icons = MapObject<Data::MaterialIcon>;

    MaterialLayer::Material s_Material;
    const Data::MaterialSource* s_Sources = nullptr;
    int s_SourceCount = 0, s_Source = 0;
    constexpr int NoStep = -1000;
    std::vector<Data::PlaceCluster> s_Marks; // at the zoom of s_MarksStep, the nearest first; none for a route or region
    int s_MarksStep = NoStep;
    int s_Stop = 0; // the mark the map went to
    glm::vec2 s_From(0.0f);
    glm::vec2 s_Target(0.0f);
    Icons* s_Icon = nullptr;
    TexturedQuad* s_Picture = nullptr;
    LineRenderer* s_Lines = nullptr;

    // The areas (0.2.16): the materials asked for, each one's picture (made when an area with it is shown) and the marks
    // of the area shown
    struct AreaMark
    {
        int material; // in s_Materials
        int places;
        glm::vec2 at; // on the map: one of its places, moved a little when another material's mark is there
    };
    std::vector<MaterialLayer::Material> s_Materials;
    std::vector<TexturedQuad*> s_Pictures;
    std::vector<Data::MaterialArea> s_Areas;
    std::vector<AreaMark> s_AreaMarks;
    int s_Area = 0, s_AreaMaterials = 0; // the area shown; how many of the materials have one

    // The places of its own (0.2.17); their pictures are in s_Pictures, the set shown is s_Source and the place s_Stop
    std::vector<MaterialLayer::PlaceSet> s_Sets;
    std::vector<std::string> s_PicturePaths; // of s_Pictures, each made when a set that has it is shown
    std::vector<Data::PlacePoint> s_SetPoints; // the places of the set shown, when they are drawn together
    bool s_OverMap = false;
    // The weapons of the Hinox the map went to, for the panel (0.2.18; with a card open it would be out of the middle)
    int s_Weapons[Data::HinoxMostWeapons] = {-1, -1, -1};
    TexturedQuad* s_WeaponPictures[Data::HinoxMostWeapons] = {};

    glm::vec2 OnMap(const Data::PlacePoint& p)
    {
        return glm::vec2(p.x, -p.z) * UnitsPerMetre;
    }

    const Data::PlaceGroup& Group()
    {
        return Data::PlaceGroups[s_Sources[s_Source].group];
    }

    const Data::PlacePoint* Points()
    {
        return Data::PlacePoints + Group().first;
    }

    bool Together()
    {
        return !s_Sets.empty() && s_Sets[static_cast<size_t>(s_Source)].together;
    }

    // Whether what is shown is drawn as marks with their number: a material's points, or places together
    bool HasMarks()
    {
        return s_Sets.empty() ? s_SourceCount > 0 && Group().kind == Data::PlaceKind::Points : Together();
    }

    std::string Thousands(int n)
    {
        std::string text = std::to_string(n);
        for (int i = static_cast<int>(text.size()) - 3; i > 0; i -= 3)
            text.insert(static_cast<size_t>(i), ",");
        return text;
    }

    std::string DistanceText(float metres)
    {
        if (metres < 1000.0f)
            return std::to_string(static_cast<int>(std::round(metres / 10.0f)) * 10) + " m";
        return std::to_string(static_cast<int>(metres / 1000.0f)) + "." +
               std::to_string(static_cast<int>(metres / 100.0f) % 10) + " km";
    }

    int ZoomStep()
    {
        return static_cast<int>(std::floor(std::log2(Map::m_Zoom) * 2.0f));
    }

    float ZoomOf(int step) // the smallest zoom of the step
    {
        return std::pow(2.0f, static_cast<float>(step) * 0.5f);
    }

    float ClusterMetres(int step)
    {
        return ClusterPixels / ZoomOf(step) / UnitsPerMetre;
    }

    // The marks at the map's zoom, the nearest to s_From first. They are made again at each half of a doubling of the
    // zoom, not at every frame of it; the one the map went to last stays the current one.
    void PrepareMarks()
    {
        const int step = ZoomStep();
        if (step == s_MarksStep)
            return;
        const bool first = s_MarksStep == NoStep;
        s_MarksStep = step;
        s_Marks = Together() ? Data::ClusterPlaces(s_SetPoints.data(), static_cast<int>(s_SetPoints.size()), ClusterMetres(step))
                             : Data::ClusterPlaces(Points(), Group().count, ClusterMetres(step));
        std::sort(s_Marks.begin(), s_Marks.end(), [](const Data::PlaceCluster& a, const Data::PlaceCluster& b) {
            return glm::distance(OnMap(a.at), s_From) < glm::distance(OnMap(b.at), s_From);
        });
        s_Stop = 0;
        if (first)
            s_Target = OnMap(s_Marks[0].at);
        else
            for (size_t i = 1; i < s_Marks.size(); ++i)
                if (glm::distance(OnMap(s_Marks[i].at), s_Target) <
                    glm::distance(OnMap(s_Marks[static_cast<size_t>(s_Stop)].at), s_Target))
                    s_Stop = static_cast<int>(i);
    }

    void RenderRoute()
    {
        const Data::PlaceGroup& group = Group();
        const float width = 5.0f / Map::m_Zoom;
        for (int pass = 0; pass < 2; ++pass) // a dark edge under the line
            for (int i = 0; i + 1 < group.count; i += 2)
            {
                if (s_Lines->IsFull())
                    s_Lines->RenderLines(Map::m_ProjectionMatrix, Map::m_ViewMatrix);
                s_Lines->AddSegment(OnMap(Points()[i]), OnMap(Points()[i + 1]), pass == 0 ? width * 1.9f : width,
                                    pass == 0 ? glm::vec4(0.02f, 0.03f, 0.04f, 0.75f) : glm::vec4(Ui::Colors::Accent, 1.0f));
            }
        s_Lines->RenderLines(Map::m_ProjectionMatrix, Map::m_ViewMatrix);
    }

    void RenderRegion()
    {
        const Data::PlaceGroup& group = Group();
        for (int i = 0; i + 1 < group.count; i += 2)
        {
            const glm::vec2 a = Map::MapToScreen(OnMap(Points()[i])), b = Map::MapToScreen(OnMap(Points()[i + 1]));
            Ui::Shapes().AddRect(std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y),
                                 glm::vec4(Ui::Colors::Accent, 0.34f));
        }
        Ui::FlushShapes(Map::m_ProjectionMatrix);
    }

    bool DrawPicture(int material, const glm::vec2& at, float size, glm::mat4* projection, glm::mat4* view);

    void RenderMarks()
    {
        PrepareMarks();
        std::vector<const Data::PlaceCluster*> seen;
        for (const Data::PlaceCluster& mark : s_Marks)
            if (Map::IsInView(OnMap(mark.at), 40.0f / Map::m_Zoom) && seen.size() < static_cast<size_t>(MaxIcons))
                seen.push_back(&mark);

        int drawn = 0;
        const auto flushSome = [&drawn]() // the batch takes some 12,000 vertices
        {
            if (++drawn % 40 == 0)
                Ui::FlushShapes(Map::m_ProjectionMatrix);
        };
        for (const Data::PlaceCluster* mark : seen)
        {
            const glm::vec2 at = Map::MapToScreen(OnMap(mark->at));
            Ui::Shapes().AddCircle(at, DiscRadius + 1.5f, glm::vec4(Ui::Colors::Accent, 0.9f));
            Ui::Shapes().AddCircle(at, DiscRadius, glm::vec4(0.04f, 0.07f, 0.09f, 1.0f));
            flushSome();
        }
        Ui::FlushShapes(Map::m_ProjectionMatrix);
        if (Together())
            for (const Data::PlaceCluster* mark : seen)
                DrawPicture(s_Sets[static_cast<size_t>(s_Source)].places[0].picture, OnMap(mark->at),
                            IconPixels / Map::m_Zoom, &Map::m_ProjectionMatrix, &Map::m_ViewMatrix);
        else if (Icons::m_Texture != nullptr && Icons::m_Texture->m_Width > 0)
        {
            Icons::m_Mesh.Clear();
            Icons::m_Scale = IconPixels / Map::m_Zoom / static_cast<float>(Icons::m_Texture->m_Width);
            for (const Data::PlaceCluster* mark : seen)
            {
                s_Icon->m_Position = OnMap(mark->at);
                s_Icon->AddToMesh();
            }
            Icons::Render();
        }
        // How many places a mark stands for, on its lower right
        constexpr float Scale = 0.36f, PillHeight = 21.0f;
        glm::mat4 noView(1.0f);
        glm::mat4* const view = Map::m_Font.m_ViewMatrix;
        Map::m_Font.m_ViewMatrix = &noView;
        Map::m_Font.BeginBatch();
        for (const Data::PlaceCluster* mark : seen)
        {
            if (mark->count < 2)
                continue;
            const std::string text = std::to_string(mark->count);
            const glm::vec2 at = Map::MapToScreen(OnMap(mark->at)) + glm::vec2(15.0f, -17.0f);
            const float width = std::max(PillHeight, Ui::TextWidth(text, Scale) * Ui::Zoom + 11.0f);
            Ui::Shapes().AddRoundedRect(at.x - width * 0.5f, at.y - PillHeight * 0.5f, at.x + width * 0.5f,
                                        at.y + PillHeight * 0.5f, PillHeight * 0.5f, glm::vec4(Ui::Colors::Accent, 1.0f));
            const glm::vec2 middle = Ui::FromScreen(at);
            Ui::Text(text, glm::vec2(middle.x, middle.y - SwitchStyle::CapHeight(Map::m_Font, Scale) * 0.5f), Scale,
                     glm::vec3(0.02f, 0.05f, 0.07f), ALIGN_CENTER);
            flushSome();
        }
        Ui::FlushShapes(Map::m_ProjectionMatrix);
        Map::m_Font.RenderBatch();
        Map::m_Font.m_ViewMatrix = view;
    }

    void ClearAreas()
    {
        for (TexturedQuad*& picture : s_Pictures)
            delete picture;
        s_Pictures.clear();
        s_Materials.clear();
        s_Areas.clear();
        s_AreaMarks.clear();
        s_MarksStep = NoStep;
        s_Area = 0;
        s_Sets.clear();
        s_PicturePaths.clear();
        s_SetPoints.clear();
        s_OverMap = false;
        for (int i = 0; i < Data::HinoxMostWeapons; ++i)
        {
            s_Weapons[i] = -1;
            delete s_WeaponPictures[i];
            s_WeaponPictures[i] = nullptr;
        }
    }

    const std::vector<MaterialLayer::Place>& SetPlaces()
    {
        return s_Sets[static_cast<size_t>(s_Source)].places;
    }

    // What the set shown needs: its pictures and, for places together, their points
    void TakeSet()
    {
        s_SetPoints.clear();
        for (size_t set = 0; set < s_Sets.size(); ++set)
        {
            if (!s_OverMap && static_cast<int>(set) != s_Source)
                continue;
            for (const MaterialLayer::Place& place : s_Sets[set].places)
            {
                TexturedQuad*& picture = s_Pictures[static_cast<size_t>(place.picture)];
                std::string& path = s_PicturePaths[static_cast<size_t>(place.picture)];
                if (picture == nullptr && !path.empty() && access(path.c_str(), R_OK) == 0)
                {
                    picture = new TexturedQuad();
                    picture->Create(path);
                }
                path.clear(); // looked for once
                if (Together())
                    s_SetPoints.push_back({place.at.x / UnitsPerMetre, -place.at.y / UnitsPerMetre});
            }
        }
    }

    // What hangs from the Hinox the map went to, as on its card (ObjectInfo)
    void TakeWeapons()
    {
        const MaterialLayer::Place* const place = s_OverMap ? nullptr : MaterialLayer::CurrentPlace();
        const Data::HinoxNecklace* const necklace =
            place != nullptr && place->hash != 0 && place->type == static_cast<int>(Data::ObjectType::Hinox)
                ? Data::FindHinoxNecklace(place->hash) : nullptr;
        for (int i = 0; i < Data::HinoxMostWeapons; ++i)
        {
            const int weapon = necklace == nullptr ? -1
                : Data::HinoxWeaponAt(*necklace, i, SavefileIO::CurrentState.weaponLevel);
            if (weapon == s_Weapons[i])
                continue;
            s_Weapons[i] = weapon;
            delete s_WeaponPictures[i];
            s_WeaponPictures[i] = nullptr;
            if (weapon < 0)
                continue;
            const std::string path = std::string("sdmc:/switch/botw-compendium/icons/items/") +
                                     Data::HinoxWeaponTable[weapon].actor + ".png";
            if (access(path.c_str(), R_OK) == 0)
            {
                s_WeaponPictures[i] = new TexturedQuad();
                s_WeaponPictures[i]->Create(path);
            }
        }
    }

    // The map to the area of s_Area, with the pictures of what it has.
    void GoToArea()
    {
        const Data::MaterialArea& area = s_Areas[static_cast<size_t>(s_Area)];
        s_Target = OnMap(area.center);
        s_MarksStep = NoStep;
        for (const Data::AreaMaterial& m : area.materials)
        {
            TexturedQuad*& picture = s_Pictures[static_cast<size_t>(m.index)];
            const std::string& path = s_Materials[static_cast<size_t>(m.index)].picture;
            if (picture != nullptr || access(path.c_str(), R_OK) != 0)
                continue;
            picture = new TexturedQuad();
            picture->Create(path);
        }
    }

    bool DrawPicture(int material, const glm::vec2& at, float size, glm::mat4* projection, glm::mat4* view)
    {
        TexturedQuad* picture = s_Pictures[static_cast<size_t>(material)];
        if (picture == nullptr || !picture->m_Texture || picture->m_Texture->m_Height <= 0)
            return false;
        picture->m_ProjectionMatrix = projection;
        picture->m_ViewMatrix = view;
        picture->m_Scale = size / static_cast<float>(std::max(picture->m_Texture->m_Width, picture->m_Texture->m_Height));
        picture->m_Position = at;
        picture->Render();
        return true;
    }

    // Moves apart the marks of an area that cover each other: never more than what a mark stands for.
    void SpreadAreaMarks(float apart, float most)
    {
        std::vector<glm::vec2> from;
        for (const AreaMark& mark : s_AreaMarks)
            from.push_back(mark.at);
        for (int round = 0; round < 40; ++round)
        {
            bool moved = false;
            for (size_t i = 0; i < s_AreaMarks.size(); ++i)
                for (size_t k = i + 1; k < s_AreaMarks.size(); ++k)
                {
                    glm::vec2 way = s_AreaMarks[k].at - s_AreaMarks[i].at;
                    const float distance = glm::length(way);
                    if (distance >= apart)
                        continue;
                    // On the very same place: each pair its own way
                    way = distance > 0.01f ? way / distance
                                           : glm::vec2(std::cos(static_cast<float>(i + k)), std::sin(static_cast<float>(i + k)));
                    const glm::vec2 push = way * ((apart - distance) * 0.5f);
                    s_AreaMarks[i].at -= push;
                    s_AreaMarks[k].at += push;
                    moved = true;
                }
            for (size_t i = 0; i < s_AreaMarks.size(); ++i)
            {
                const glm::vec2 off = s_AreaMarks[i].at - from[i];
                if (glm::length(off) > most)
                    s_AreaMarks[i].at = from[i] + off * (most / glm::length(off));
            }
            if (!moved)
                return;
        }
    }

    // The circles of the areas, numbered, and in the one shown where each material is.
    void RenderAreas()
    {
        const Data::MaterialArea& shown = s_Areas[static_cast<size_t>(s_Area)];
        constexpr float Disc = 17.0f, Picture = 28.0f, Scale = 0.33f, PillHeight = 18.0f;
        const int step = ZoomStep();
        const bool marks = Map::m_Zoom >= 1.0f; // from farther only the circles, all with their numbers
        if (marks && step != s_MarksStep)
        {
            s_MarksStep = step;
            // As near as the marks can stand, but with many materials joined farther, so that they do not fill the circle;
            // the nearer the map, the more of them
            const float zoom = ZoomOf(step) / AreaZoom;
            const size_t most = static_cast<size_t>(AreaMarksMost * zoom * zoom);
            for (float metres = ClusterMetres(step);; metres *= 1.25f)
            {
                s_AreaMarks.clear();
                for (const Data::AreaMaterial& m : shown.materials)
                {
                    const std::vector<Data::PlacePoint> places = Data::PlacesInArea(
                        s_Materials[static_cast<size_t>(m.index)].item, shown.center, Data::AreaRadius, Map::m_LoadMasterMode);
                    for (const Data::PlaceCluster& mark : Data::ClusterPlaces(places.data(), static_cast<int>(places.size()), metres))
                        s_AreaMarks.push_back({m.index, mark.count, OnMap(mark.at)});
                }
                if (s_AreaMarks.size() <= most || metres > Data::AreaRadius * 2.0f)
                    break;
            }
            SpreadAreaMarks((Disc * 2.0f + 4.0f) / ZoomOf(step), ClusterPixels / ZoomOf(step));
        }
        const float radius = Data::AreaRadius * UnitsPerMetre * Map::m_Zoom;
        for (size_t i = 0; i < s_Areas.size(); ++i)
        {
            const bool current = static_cast<int>(i) == s_Area;
            const glm::vec2 at = Map::MapToScreen(OnMap(s_Areas[i].center));
            if (!Map::IsInView(OnMap(s_Areas[i].center), Data::AreaRadius * UnitsPerMetre))
                continue;
            Ui::Shapes().AddCircle(at, radius, glm::vec4(Ui::Colors::Accent, current ? 0.10f : 0.05f));
            Ui::Shapes().AddRing(at, radius - (current ? 3.0f : 2.0f), radius, glm::vec4(Ui::Colors::Accent, current ? 0.95f : 0.55f));
            Ui::FlushShapes(Map::m_ProjectionMatrix);
        }

        static const std::vector<AreaMark> none;
        const std::vector<AreaMark>& seen = marks ? s_AreaMarks : none;
        int drawn = 0;
        const auto flushSome = [&drawn]()
        {
            if (++drawn % 40 == 0)
                Ui::FlushShapes(Map::m_ProjectionMatrix);
        };
        for (const AreaMark& mark : seen)
        {
            const glm::vec2 at = Map::MapToScreen(mark.at);
            Ui::Shapes().AddCircle(at, Disc + 1.5f, glm::vec4(Ui::Colors::Accent, 0.9f));
            Ui::Shapes().AddCircle(at, Disc, glm::vec4(0.04f, 0.07f, 0.09f, 1.0f));
            flushSome();
        }
        Ui::FlushShapes(Map::m_ProjectionMatrix);
        for (const AreaMark& mark : seen)
            DrawPicture(mark.material, mark.at, Picture / Map::m_Zoom, &Map::m_ProjectionMatrix, &Map::m_ViewMatrix);

        // How many places a mark stands for, and the numbers of the areas
        glm::mat4 noView(1.0f);
        glm::mat4* const view = Map::m_Font.m_ViewMatrix;
        Map::m_Font.m_ViewMatrix = &noView;
        Map::m_Font.BeginBatch();
        const auto pill = [&](const std::string& text, const glm::vec2& at, float scale, float height)
        {
            const float width = std::max(height, Ui::TextWidth(text, scale) * Ui::Zoom + 9.0f);
            Ui::Shapes().AddRoundedRect(at.x - width * 0.5f, at.y - height * 0.5f, at.x + width * 0.5f, at.y + height * 0.5f,
                                        height * 0.5f, glm::vec4(Ui::Colors::Accent, 1.0f));
            const glm::vec2 middle = Ui::FromScreen(at);
            Ui::Text(text, glm::vec2(middle.x, middle.y - SwitchStyle::CapHeight(Map::m_Font, scale) * 0.5f), scale,
                     glm::vec3(0.02f, 0.05f, 0.07f), ALIGN_CENTER);
            flushSome();
        };
        for (const AreaMark& mark : seen)
            if (mark.places > 1)
                pill(std::to_string(mark.places), Map::MapToScreen(mark.at) + glm::vec2(12.0f, -14.0f), Scale, PillHeight);
        for (size_t i = 0; i < s_Areas.size(); ++i)
            if (static_cast<int>(i) != s_Area || !marks)
                pill(std::to_string(i + 1), Map::MapToScreen(OnMap(s_Areas[i].center)), 0.46f, 30.0f);
        Ui::FlushShapes(Map::m_ProjectionMatrix);
        Map::m_Font.RenderBatch();
        Map::m_Font.m_ViewMatrix = view;
    }

    // The places of its own: over the map's icons a pin that leaves what is under it in sight, else a disc on the place.
    void RenderPlaces()
    {
        constexpr float PinHeight = 40.0f, PlacePicture = 36.0f;
        const float raised = s_OverMap ? PinHeight : 0.0f;
        std::vector<const MaterialLayer::Place*> seen; // the current one last, over the others
        const MaterialLayer::Place* const current = MaterialLayer::CurrentPlace();
        for (size_t set = 0; set < s_Sets.size(); ++set)
            if (s_OverMap || static_cast<int>(set) == s_Source)
                for (const MaterialLayer::Place& place : s_Sets[set].places)
                    if (&place != current && Map::IsInView(place.at, (40.0f + raised) / Map::m_Zoom))
                        seen.push_back(&place);
        seen.push_back(current);
        for (const MaterialLayer::Place* place : seen)
        {
            const glm::vec2 at = Map::MapToScreen(place->at), disc = at + glm::vec2(0.0f, raised);
            const glm::vec4 edge = place == current ? glm::vec4(Ui::Colors::Gold, 1.0f) : glm::vec4(Ui::Colors::Accent, 0.9f);
            if (s_OverMap)
            {
                Ui::Shapes().AddRect(at.x - 1.5f, at.y, at.x + 1.5f, disc.y - DiscRadius, edge);
                Ui::Shapes().AddCircle(at, 4.0f, edge);
            }
            Ui::Shapes().AddCircle(disc, DiscRadius + (place == current ? 3.0f : 1.5f), edge);
            Ui::Shapes().AddCircle(disc, DiscRadius, glm::vec4(0.04f, 0.07f, 0.09f, 1.0f));
            Ui::FlushShapes(Map::m_ProjectionMatrix); // each with its picture: near ones cover each other whole
            DrawPicture(place->picture, place->at + glm::vec2(0.0f, raised / Map::m_Zoom), PlacePicture / Map::m_Zoom,
                        &Map::m_ProjectionMatrix, &Map::m_ViewMatrix);
        }
    }

    // The area shown and what it has: how much of each you have of what you need, and how many places. With more
    // materials than the list has room for, their pictures alone (chosen by the user, 22/12).
    void RenderAreaPanel(float edge)
    {
        constexpr float Pad = 14.0f, TitleScale = 0.44f, LineScale = Ui::CardSmall;
        const Data::MaterialArea& area = s_Areas[static_cast<size_t>(s_Area)];
        const std::string title = "Area " + std::to_string(s_Area + 1) + " of " + std::to_string(s_Areas.size());
        const std::string distance = DistanceText(glm::distance(OnMap(area.center), s_From) / UnitsPerMetre);
        const std::string count = std::to_string(area.materials.size()) + " of " + std::to_string(s_AreaMaterials) +
                                  " missing materials";
        const float left = edge + 16.0f, top = Ui::Top() - 16.0f;
        const int n = static_cast<int>(area.materials.size());
        constexpr int CellColumns = 5, ListMost = 12;
        const bool grid = n > ListMost;
        constexpr float RowHeight = 30.0f, CellWidth = 66.0f, CellHeight = 62.0f;
        float inner = std::max(Ui::TextWidth(title, TitleScale) + 14.0f + Ui::TextWidth(distance, TitleScale),
                               Ui::TextWidth(count, LineScale));
        float amounts = 0.0f, names = 0.0f, places = 0.0f;
        if (grid)
            inner = std::max(inner, CellWidth * static_cast<float>(std::min(n, CellColumns)));
        else
        {
            for (int i = 0; i < n; ++i)
            {
                const MaterialLayer::Material& m = s_Materials[static_cast<size_t>(area.materials[static_cast<size_t>(i)].index)];
                names = std::max(names, Ui::TextWidth(m.name, LineScale));
                amounts = std::max(amounts, Ui::TextWidth(m.amount, LineScale));
                places = std::max(places, Ui::TextWidth(std::to_string(area.materials[static_cast<size_t>(i)].places), LineScale));
            }
            inner = std::max(inner, 34.0f + names + 14.0f + amounts + 14.0f + places + 16.0f);
        }
        const float body = grid ? CellHeight * static_cast<float>((n + CellColumns - 1) / CellColumns)
                                : RowHeight * static_cast<float>(n);
        const float right = left + Pad + inner + Pad, bottom = top - 66.0f - body - 8.0f;
        Ui::Shapes().AddRoundedRect(left, bottom, right, top, SwitchStyle::Corner(12.0f), Ui::Colors::Bar);
        Ui::Text(title, glm::vec2(left + Pad, top - 29.0f), TitleScale, Ui::Colors::Text);
        Ui::Text(distance, glm::vec2(right - Pad, top - 29.0f), TitleScale, Ui::Colors::TextDim, ALIGN_RIGHT);
        Ui::Text(count, glm::vec2(left + Pad, top - 54.0f), LineScale, Ui::Colors::Accent);
        const float first = top - 66.0f;
        const float cap = SwitchStyle::CapHeight(Map::m_Font, LineScale) * 0.5f;
        std::vector<std::pair<int, glm::vec2>> pictures;
        for (int i = 0; i < n; ++i)
        {
            const Data::AreaMaterial& has = area.materials[static_cast<size_t>(i)];
            const MaterialLayer::Material& m = s_Materials[static_cast<size_t>(has.index)];
            if (grid)
            {
                const float x = left + Pad + CellWidth * (static_cast<float>(i % CellColumns) + 0.5f);
                const float y = first - CellHeight * static_cast<float>(i / CellColumns);
                pictures.push_back({has.index, glm::vec2(x, y - 21.0f)});
                Ui::Text(m.amount, glm::vec2(x, y - 54.0f), 0.32f, Ui::Colors::Gold, ALIGN_CENTER);
                continue;
            }
            const float middle = first - RowHeight * (static_cast<float>(i) + 0.5f);
            pictures.push_back({has.index, glm::vec2(left + Pad + 13.0f, middle)});
            Ui::Text(m.name, glm::vec2(left + Pad + 34.0f, middle - cap), LineScale, Ui::Colors::Text);
            Ui::Text(m.amount, glm::vec2(right - Pad - places - 30.0f, middle - cap), LineScale, Ui::Colors::Gold, ALIGN_RIGHT);
            Ui::Shapes().AddCircle(glm::vec2(right - Pad - places - 12.0f, middle), 4.0f, glm::vec4(Ui::Colors::Accent, 1.0f));
            Ui::Text(std::to_string(has.places), glm::vec2(right - Pad, middle - cap), LineScale, Ui::Colors::Accent, ALIGN_RIGHT);
        }
        Ui::FlushShapes();
        for (const auto& picture : pictures)
            DrawPicture(picture.first, picture.second, grid ? 38.0f : 26.0f, Ui::Projection(), nullptr);
    }
}

bool MaterialLayer::Show(const Material& material, const glm::vec2& from)
{
    const Data::MaterialSource* first = nullptr;
    const int count = Data::SourcesOf(material.item, first, Map::m_LoadMasterMode);
    if (count == 0)
        return false;
    ClearAreas();
    s_Material = material;
    s_Sources = first;
    s_SourceCount = count;
    s_Source = 0;
    if (s_Icon == nullptr)
    {
        s_Icon = new Icons();
        s_Lines = new LineRenderer(1024);
    }
    delete s_Picture;
    s_Picture = nullptr;
    delete Icons::m_Texture;
    Icons::m_Texture = nullptr;
    if (access(material.picture.c_str(), R_OK) == 0)
    {
        Icons::Init(material.picture, MaxIcons); // the shader and the mesh the first time only
        Icons::m_Mesh.m_Texture = Icons::m_Texture;
        s_Picture = new TexturedQuad();
        s_Picture->Create(material.picture);
    }
    s_From = from;
    return true;
}

bool MaterialLayer::ShowAreas(const std::vector<Material>& materials, const glm::vec2& from)
{
    std::vector<uint32_t> items;
    for (const Material& material : materials)
        items.push_back(material.item);
    int covered = 0;
    std::vector<Data::MaterialArea> areas = Data::BestAreas(items, covered, Map::m_LoadMasterMode);
    if (areas.empty())
        return false;
    Close();
    s_Areas = std::move(areas);
    s_AreaMaterials = covered;
    s_Materials = materials;
    s_Pictures.assign(materials.size(), nullptr);
    s_From = from;
    return true;
}

bool MaterialLayer::ShowsAreas()
{
    return !s_Areas.empty();
}

bool MaterialLayer::ShowPlaces(const std::vector<PlaceSet>& sets, const std::vector<std::string>& pictures, int first,
                               bool overMap, const glm::vec2& from)
{
    for (const PlaceSet& set : sets)
        if (set.places.empty())
            return false;
    if (first < 0 || first >= static_cast<int>(sets.size()))
        return false;
    Close();
    s_Sets = sets;
    s_OverMap = overMap;
    s_SourceCount = static_cast<int>(sets.size());
    s_Source = first;
    s_Stop = 0;
    s_From = from;
    for (PlaceSet& set : s_Sets)
        std::sort(set.places.begin(), set.places.end(), [](const Place& a, const Place& b) {
            return glm::distance(a.at, s_From) < glm::distance(b.at, s_From);
        });
    s_PicturePaths = pictures;
    s_Pictures.assign(pictures.size(), nullptr);
    TakeSet();
    return true;
}

bool MaterialLayer::OverMap()
{
    return s_OverMap;
}

const MaterialLayer::Place* MaterialLayer::CurrentPlace()
{
    return s_Sets.empty() || Together() ? nullptr : &SetPlaces()[static_cast<size_t>(s_Stop)];
}

bool MaterialLayer::ShowsPlaces()
{
    return !s_Sets.empty();
}

std::string MaterialLayer::PlaceName()
{
    return s_Sets.empty() ? std::string()
                          : s_Sets[static_cast<size_t>(s_Source)].name + ": " + s_Sets[static_cast<size_t>(s_Source)].label;
}

void MaterialLayer::Locate()
{
    if (!Active())
        return;
    if (ShowsAreas())
    {
        GoToArea();
        return;
    }
    s_Marks.clear();
    s_MarksStep = NoStep;
    s_Stop = 0;
    if (!s_Sets.empty())
        TakeSet();
    TakeWeapons();
    if (HasMarks())
    {
        PrepareMarks();
        return;
    }
    if (!s_Sets.empty())
    {
        s_Target = CurrentPlace()->at;
        return;
    }
    const Data::PlaceGroup& group = Group();
    float best = -1.0f; // the nearest part of the route or region
    for (int i = 0; i + 1 < group.count; i += 2)
    {
        const glm::vec2 middle = (OnMap(Points()[i]) + OnMap(Points()[i + 1])) * 0.5f;
        const float distance = glm::distance(middle, s_From);
        if (best < 0.0f || distance < best)
        {
            best = distance;
            s_Target = middle;
        }
    }
}

void MaterialLayer::Close()
{
    s_SourceCount = 0;
    ClearAreas();
}

bool MaterialLayer::Active()
{
    return s_SourceCount > 0 || ShowsAreas();
}

int MaterialLayer::SourceCount()
{
    return s_SourceCount;
}

void MaterialLayer::StepSource(int step)
{
    if (s_SourceCount < 2)
        return;
    s_Source = ((s_Source + step) % s_SourceCount + s_SourceCount) % s_SourceCount;
}

bool MaterialLayer::HasStops()
{
    return ShowsAreas() ? s_Areas.size() > 1
         : !s_Sets.empty() && !Together() ? SetPlaces().size() > 1 : Active() && s_Marks.size() > 1;
}

void MaterialLayer::StepStop(int step)
{
    if (!HasStops())
        return;
    if (ShowsAreas())
    {
        const int areas = static_cast<int>(s_Areas.size());
        s_Area = ((s_Area + step) % areas + areas) % areas;
        GoToArea();
        return;
    }
    const bool marks = HasMarks();
    const int count = static_cast<int>(marks ? s_Marks.size() : SetPlaces().size());
    s_Stop = ((s_Stop + step) % count + count) % count;
    if (!marks)
    {
        s_Target = CurrentPlace()->at;
        TakeWeapons();
        return;
    }
    s_Target = OnMap(s_Marks[static_cast<size_t>(s_Stop)].at);
}

glm::vec2 MaterialLayer::Target()
{
    return s_Target;
}

float MaterialLayer::ZoomFor(float current)
{
    if (ShowsAreas())
        return AreaZoom;
    if (s_OverMap)
        return std::max(current, 2.0f); // a town at a glance
    if (!s_Sets.empty())
        return std::max(1.4f, std::min(current, 3.0f));
    return Group().kind == Data::PlaceKind::Points ? std::max(1.4f, std::min(current, 3.0f)) : std::min(current, 0.6f);
}

void MaterialLayer::Render()
{
    if (!Active())
        return;
    if (ShowsAreas())
        RenderAreas();
    else if (HasMarks())
        RenderMarks();
    else if (!s_Sets.empty())
        RenderPlaces();
    else if (Group().kind == Data::PlaceKind::Route)
        RenderRoute();
    else
        RenderRegion();
}

void MaterialLayer::RenderPanel(float edge)
{
    if (!Active())
        return;
    if (ShowsAreas())
    {
        RenderAreaPanel(edge);
        return;
    }
    constexpr float Pad = 12.0f, Box = 48.0f, NameScale = 0.44f, LineScale = Ui::CardSmall;
    const PlaceSet* const set = s_Sets.empty() ? nullptr : &s_Sets[static_cast<size_t>(s_Source)];
    const std::string name = set ? set->name : s_Material.name, amount = set ? set->amount : s_Material.amount;
    const Place* const current = CurrentPlace();
    TexturedQuad* const picture = set ? s_Pictures[static_cast<size_t>((current ? *current : set->places[0]).picture)]
                                      : s_Picture;
    std::string source = current && !current->text.empty() ? current->text : set ? set->label : Group().label;
    if (set ? !s_OverMap && !(current && !current->text.empty()) : Group().kind == Data::PlaceKind::Points)
        source += "  " + Thousands(set ? static_cast<int>(set->places.size()) : Group().count);
    std::string place;
    if (set || !s_Marks.empty())
    {
        const glm::vec2 at = current ? current->at : OnMap(s_Marks[static_cast<size_t>(s_Stop)].at);
        const std::string distance = DistanceText(glm::distance(at, s_From) / UnitsPerMetre);
        // Over the map each place is a set of its own
        const int stop = s_OverMap ? s_Source : s_Stop;
        const int stops = s_OverMap ? s_SourceCount : static_cast<int>(current ? set->places.size() : s_Marks.size());
        place = stops > 1 ? "Nearest " + std::to_string(stop + 1) + " of " + std::to_string(stops) + "  " + distance : distance;
    }
    const float nameWidth = Ui::TextWidth(name, NameScale);
    const float amountWidth = amount.empty() ? 0.0f : Ui::TextWidth(amount, NameScale) + 14.0f;
    // Which of the sources: as dots, or in numbers when there are too many
    constexpr int MostDots = 8;
    const std::string sourceOf = s_SourceCount > MostDots
        ? std::to_string(s_Source + 1) + "/" + std::to_string(s_SourceCount) : std::string();
    const float dots = s_SourceCount > MostDots ? Ui::TextWidth(sourceOf, LineScale) + 24.0f
                       : s_SourceCount > 1 ? 14.0f * static_cast<float>(s_SourceCount) + 6.0f : 0.0f;
    float inner = std::max(std::max(nameWidth + amountWidth, Ui::TextWidth(source, LineScale) + dots),
                           Ui::TextWidth(place, LineScale));
    constexpr float WeaponRow = 32.0f;
    int weapons = 0;
    for (int weapon : s_Weapons)
        if (weapon >= 0)
        {
            ++weapons;
            inner = std::max(inner, Ui::TextWidth(Data::HinoxWeaponTable[weapon].name, LineScale));
        }
    const float left = edge + 16.0f, top = Ui::Top() - 16.0f, head = place.empty() ? 72.0f : 92.0f;
    const float height = head + (weapons > 0 ? WeaponRow * static_cast<float>(weapons) + 8.0f : 0.0f);
    const float textLeft = left + Pad + Box + 12.0f, right = textLeft + inner + 16.0f;
    Ui::Shapes().AddRoundedRect(left, top - height, right, top, SwitchStyle::Corner(12.0f), Ui::Colors::Bar);
    const bool hasPicture = picture != nullptr && picture->m_Texture && picture->m_Texture->m_Height > 0;
    if (hasPicture)
    {
        picture->m_ProjectionMatrix = Ui::Projection();
        picture->m_ViewMatrix = nullptr;
        picture->m_Scale = Box / static_cast<float>(std::max(picture->m_Texture->m_Width, picture->m_Texture->m_Height));
        picture->m_Position = glm::vec2(left + Pad + Box * 0.5f, top - head * 0.5f);
    }
    float baseline = top - 29.0f;
    Ui::Text(name, glm::vec2(textLeft, baseline), NameScale, Ui::Colors::Text);
    if (!amount.empty())
        Ui::Text(amount, glm::vec2(textLeft + nameWidth + 14.0f, baseline), NameScale, Ui::Colors::Gold);
    baseline -= 26.0f;
    Ui::Text(source, glm::vec2(textLeft, baseline), LineScale, Ui::Colors::Accent);
    if (!sourceOf.empty())
        Ui::Text(sourceOf, glm::vec2(right - 16.0f, baseline), LineScale, Ui::Colors::TextDim, ALIGN_RIGHT);
    for (int i = 0; s_SourceCount > 1 && s_SourceCount <= MostDots && i < s_SourceCount; ++i)
        Ui::Shapes().AddCircle(glm::vec2(textLeft + Ui::TextWidth(source, LineScale) + 14.0f + 14.0f * static_cast<float>(i),
                                         baseline + 6.0f), i == s_Source ? 4.5f : 3.0f,
                               glm::vec4(i == s_Source ? Ui::Colors::Accent : Ui::Colors::TextDim, 1.0f));
    if (!place.empty())
        Ui::Text(place, glm::vec2(textLeft, baseline - 23.0f), LineScale, Ui::Colors::TextDim);
    std::vector<std::pair<TexturedQuad*, float>> hanging;
    float middle = top - head - WeaponRow * 0.5f;
    for (int i = 0; i < Data::HinoxMostWeapons; ++i)
    {
        if (s_Weapons[i] < 0)
            continue;
        Ui::Text(Data::HinoxWeaponTable[s_Weapons[i]].name,
                 glm::vec2(textLeft, middle - SwitchStyle::CapHeight(Map::m_Font, LineScale) * 0.5f), LineScale, Ui::Colors::Text);
        if (s_WeaponPictures[i] != nullptr && s_WeaponPictures[i]->m_Texture && s_WeaponPictures[i]->m_Texture->m_Height > 0)
            hanging.push_back({s_WeaponPictures[i], middle});
        middle -= WeaponRow;
    }
    Ui::FlushShapes();
    for (const auto& weapon : hanging)
    {
        weapon.first->m_ProjectionMatrix = Ui::Projection();
        weapon.first->m_ViewMatrix = nullptr;
        weapon.first->m_Scale = 30.0f / static_cast<float>(std::max(weapon.first->m_Texture->m_Width, weapon.first->m_Texture->m_Height));
        weapon.first->m_Position = glm::vec2(left + Pad + Box * 0.5f, weapon.second);
        weapon.first->Render();
    }
    if (hasPicture)
        picture->Render();
}

void MaterialLayer::Destroy()
{
    Close();
    delete s_Picture;
    s_Picture = nullptr;
    delete s_Icon; // its image, shader and mesh with it
    s_Icon = nullptr;
    delete s_Lines;
    s_Lines = nullptr;
}
#endif
