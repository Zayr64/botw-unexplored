#ifdef BOTW_COMPANION
#include "MaterialLayer.h"

#include <algorithm>
#include <cmath>
#include <unistd.h>
#include <vector>

#include <glm/geometric.hpp>

#include "Graphics/LineRenderer.h"
#include "Graphics/Quad.h"
#include "Graphics/ShapeBatch.h"
#include "Map.h"
#include "MapObject.hpp"
#include "MaterialPlaces.h"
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

    std::string Thousands(int n)
    {
        std::string text = std::to_string(n);
        for (int i = static_cast<int>(text.size()) - 3; i > 0; i -= 3)
            text.insert(static_cast<size_t>(i), ",");
        return text;
    }

    // The marks at the map's zoom, the nearest to s_From first. They are made again at each half of a doubling of the
    // zoom, not at every frame of it; the one the map went to last stays the current one.
    void PrepareMarks()
    {
        const int step = static_cast<int>(std::floor(std::log2(Map::m_Zoom) * 2.0f));
        if (step == s_MarksStep)
            return;
        const bool first = s_MarksStep == NoStep;
        s_MarksStep = step;
        const float zoom = std::pow(2.0f, static_cast<float>(step) * 0.5f);
        s_Marks = Data::ClusterPlaces(Points(), Group().count, ClusterPixels / zoom / UnitsPerMetre);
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
        if (Icons::m_Texture != nullptr && Icons::m_Texture->m_Width > 0)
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
}

bool MaterialLayer::Show(const Material& material, const glm::vec2& from)
{
    const Data::MaterialSource* first = nullptr;
    const int count = Data::SourcesOf(material.item, first);
    if (count == 0)
        return false;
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

void MaterialLayer::Locate()
{
    if (!Active())
        return;
    s_Marks.clear();
    s_MarksStep = NoStep;
    s_Stop = 0;
    const Data::PlaceGroup& group = Group();
    if (group.kind == Data::PlaceKind::Points)
    {
        PrepareMarks();
        return;
    }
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
}

bool MaterialLayer::Active()
{
    return s_SourceCount > 0;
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
    return Active() && s_Marks.size() > 1;
}

void MaterialLayer::StepStop(int step)
{
    if (!HasStops())
        return;
    const int count = static_cast<int>(s_Marks.size());
    s_Stop = ((s_Stop + step) % count + count) % count;
    s_Target = OnMap(s_Marks[static_cast<size_t>(s_Stop)].at);
}

glm::vec2 MaterialLayer::Target()
{
    return s_Target;
}

float MaterialLayer::LargestZoom()
{
    return Group().kind == Data::PlaceKind::Points ? 0.0f : 0.6f;
}

void MaterialLayer::Render()
{
    if (!Active())
        return;
    if (Group().kind == Data::PlaceKind::Route)
        RenderRoute();
    else if (Group().kind == Data::PlaceKind::Region)
        RenderRegion();
    else
        RenderMarks();
}

void MaterialLayer::RenderPanel()
{
    if (!Active())
        return;
    constexpr float Pad = 12.0f, Box = 48.0f, NameScale = 0.44f, LineScale = Ui::CardSmall;
    const Data::PlaceGroup& group = Group();
    std::string source = group.label;
    if (group.kind == Data::PlaceKind::Points)
        source += "  " + Thousands(group.count);
    std::string place;
    if (!s_Marks.empty())
    {
        const float metres = glm::distance(OnMap(s_Marks[static_cast<size_t>(s_Stop)].at), s_From) / UnitsPerMetre;
        const std::string distance = metres < 1000.0f
            ? std::to_string(static_cast<int>(std::round(metres / 10.0f)) * 10) + " m"
            : std::to_string(static_cast<int>(metres / 1000.0f)) + "." +
                  std::to_string(static_cast<int>(metres / 100.0f) % 10) + " km";
        place = s_Marks.size() > 1 ? "Nearest " + std::to_string(s_Stop + 1) + " of " + std::to_string(s_Marks.size()) + "  " + distance
                                   : distance;
    }
    const float nameWidth = Ui::TextWidth(s_Material.name, NameScale);
    const float amountWidth = s_Material.amount.empty() ? 0.0f : Ui::TextWidth(s_Material.amount, NameScale) + 14.0f;
    const float dots = s_SourceCount > 1 ? 14.0f * static_cast<float>(s_SourceCount) + 6.0f : 0.0f;
    const float inner = std::max(std::max(nameWidth + amountWidth, Ui::TextWidth(source, LineScale) + dots),
                                 Ui::TextWidth(place, LineScale));
    const float left = Ui::Left() + 16.0f, top = Ui::Top() - 16.0f, height = place.empty() ? 72.0f : 92.0f;
    const float textLeft = left + Pad + Box + 12.0f, right = textLeft + inner + 16.0f;
    Ui::Shapes().AddRoundedRect(left, top - height, right, top, SwitchStyle::Corner(12.0f), Ui::Colors::Bar);
    if (s_Picture != nullptr && s_Picture->m_Texture && s_Picture->m_Texture->m_Height > 0)
    {
        s_Picture->m_ProjectionMatrix = Ui::Projection();
        s_Picture->m_ViewMatrix = nullptr;
        s_Picture->m_Scale = Box / static_cast<float>(std::max(s_Picture->m_Texture->m_Width, s_Picture->m_Texture->m_Height));
        s_Picture->m_Position = glm::vec2(left + Pad + Box * 0.5f, top - height * 0.5f);
    }
    float baseline = top - 29.0f;
    Ui::Text(s_Material.name, glm::vec2(textLeft, baseline), NameScale, Ui::Colors::Text);
    if (!s_Material.amount.empty())
        Ui::Text(s_Material.amount, glm::vec2(textLeft + nameWidth + 14.0f, baseline), NameScale, Ui::Colors::Gold);
    baseline -= 26.0f;
    Ui::Text(source, glm::vec2(textLeft, baseline), LineScale, Ui::Colors::Accent);
    for (int i = 0; s_SourceCount > 1 && i < s_SourceCount; ++i) // which of the sources, as dots
        Ui::Shapes().AddCircle(glm::vec2(textLeft + Ui::TextWidth(source, LineScale) + 14.0f + 14.0f * static_cast<float>(i),
                                         baseline + 6.0f), i == s_Source ? 4.5f : 3.0f,
                               glm::vec4(i == s_Source ? Ui::Colors::Accent : Ui::Colors::TextDim, 1.0f));
    if (!place.empty())
        Ui::Text(place, glm::vec2(textLeft, baseline - 23.0f), LineScale, Ui::Colors::TextDim);
    Ui::FlushShapes();
    if (s_Picture != nullptr && s_Picture->m_Texture)
        s_Picture->Render();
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
