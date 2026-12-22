#include "Ui.h"

#include <cmath>
#include <cstdio>
#include <sstream>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Graphics/Font.h"
#include "Graphics/Quad.h"
#include "Graphics/ShapeBatch.h"
#include "Graphics/Texture2D.h"
#include "Localization.h"
#include "Map.h"
#include "SavefileIO.h"
#include "SwitchStyle.h"

namespace Ui
{
    // zayr31: the colours BotW Compendium uses too (SwitchStyle); the panel and the bars let the map show through.
    namespace Colors
    {
        const glm::vec4 Panel(SwitchStyle::MapPanel);
        const glm::vec4 Bar(SwitchStyle::BarRgb, 0.84f);
        const glm::vec4 Hairline(SwitchStyle::Hairline);
        const glm::vec4 RowOn(SwitchStyle::RowOn);
        const glm::vec4 RowOff(SwitchStyle::Lift(0.07f));
        const glm::vec4 Track(SwitchStyle::Lift(0.16f));
        const glm::vec3 Text(SwitchStyle::TextColor);
        const glm::vec3 TextDim(SwitchStyle::TextDim);
        const glm::vec3 Accent(SwitchStyle::Accent);
        const glm::vec3 Gold(SwitchStyle::Gold);
        const glm::vec3 Good(SwitchStyle::Good);
        const glm::vec3 Warn(SwitchStyle::Warn);
    }
}

namespace
{
    constexpr float HintScale = 0.36f;
    constexpr float CapHeightPerScale = 34.4f; // height of a capital letter of the 48 px font
    constexpr int ToastFrames = 210;           // about 3.5 s

    ShapeBatch* s_Shapes = nullptr;
    glm::mat4 s_Projection(1.0f);
    float s_TopInset = 0.0f; // screen pixels
    unsigned int s_Frame = 0;
    std::string s_Toast;
    bool s_ToastWarning = false;
    int s_ToastFramesLeft = 0;
    // The block's header line, drawn by CardEnd only when a body follows (0.2.8: a card without one, a wall or a
    // Molduga, had the line and a gap of 40 under it)
    bool s_HeaderLinePending = false;
    float s_HeaderLineLeft = 0.0f, s_HeaderLineY = 0.0f, s_HeaderBodyTop = 0.0f;

    // The line under a card's header at `y`; `bodyTop` is where a body would start.
    float HeaderLine(float left, float y, float bodyTop)
    {
        if (Ui::CardBlock)
        {
            s_HeaderLinePending = true;
            s_HeaderLineLeft = left;
            s_HeaderLineY = y;
            s_HeaderBodyTop = bodyTop;
        }
        else
            Ui::Shapes().AddRect(left, y - 1.0f, left + Ui::PanelInner(), y, Ui::Colors::Hairline);
        return bodyTop;
    }

    const glm::vec4 CapColor(0.93f, 0.95f, 0.96f, 1.0f);
    const glm::vec3 CapTextColor(0.05f, 0.07f, 0.09f);

    glm::vec4 WithAlpha(const glm::vec3& color, float alpha)
    {
        return glm::vec4(color, alpha);
    }

    std::vector<std::string> ButtonNames(const std::string& buttons)
    {
        std::vector<std::string> names;
        std::istringstream stream(buttons);
        for (std::string name; stream >> name;)
            names.push_back(name);
        return names;
    }

    // The Switch's own symbol of a button (SwitchStyle); "" without the Nintendo Extension font (the caps below are
    // drawn then).
    std::string ButtonGlyphs(const std::string& button)
    {
        return SwitchStyle::ButtonGlyphs(Map::m_Font, button);
    }

    // The scale that draws the symbols as tall as the caps (25): measured on the A once.
    float GlyphScale()
    {
        static float scale = 0.0f;
        if (scale == 0.0f)
            scale = SwitchStyle::GlyphScale(Map::m_Font, 25.0f);
        return scale;
    }

    float CapWidth(const std::string& button)
    {
        const std::string glyphs = ButtonGlyphs(button);
        if (!glyphs.empty())
            return Ui::TextWidth(glyphs, GlyphScale());
        if (button.size() == 1)
            return 24.0f;
        return Ui::TextWidth(button, 0.28f) + 14.0f;
    }

    // One button cap with its left edge at x, centred on centerY.
    void DrawCap(const std::string& button, float x, float centerY)
    {
        ShapeBatch& shapes = Ui::Shapes();
        const float width = CapWidth(button);
        const std::string glyphs = ButtonGlyphs(button);
        if (!glyphs.empty())
        {
            // The symbol centred on the bar's middle, in the colour the caps had
            const float scale = GlyphScale();
            Ui::Text(glyphs, glm::vec2(x, SwitchStyle::GlyphBaseline(Map::m_Font, scale, centerY)), scale,
                     glm::vec3(CapColor));
            return;
        }
        if (button.size() == 1)
        {
            const glm::vec2 center(x + 12.0f, centerY);
            shapes.AddCircle(center, 12.0f, CapColor);
            const glm::vec4 ink(CapTextColor, 1.0f);
            if (button == "+" || button == "-")
            {
                // The font's signs are not centred like letters: draw them.
                shapes.AddRect(center.x - 6.0f, center.y - 1.25f, center.x + 6.0f, center.y + 1.25f, ink);
                if (button == "+")
                    shapes.AddRect(center.x - 1.25f, center.y - 6.0f, center.x + 1.25f, center.y + 6.0f, ink);
                return;
            }
            Ui::Text(button, glm::vec2(center.x, centerY - CapHeightPerScale * 0.33f * 0.5f), 0.33f, CapTextColor, ALIGN_CENTER);
            return;
        }
        shapes.AddRoundedRect(x, centerY - 11.0f, x + width, centerY + 11.0f, 7.0f, CapColor);
        Ui::Text(button, glm::vec2(x + width * 0.5f, centerY - CapHeightPerScale * 0.28f * 0.5f), 0.28f, CapTextColor, ALIGN_CENTER);
    }
}

void Ui::Init()
{
    if (!s_Shapes)
        s_Shapes = new ShapeBatch();
    s_Projection = glm::ortho(Left(), Right(), Bottom(), Map::m_ScreenTop / Zoom, -1.0f, 1.0f);
}

float Ui::Left()
{
    return Map::m_ScreenLeft / Zoom;
}

float Ui::Right()
{
    return Map::m_ScreenRight / Zoom;
}

float Ui::Top()
{
    return (Map::m_ScreenTop - s_TopInset) / Zoom;
}

void Ui::SetTopInset(float screenPixels)
{
    s_TopInset = screenPixels;
}

float Ui::Bottom()
{
    return Map::m_ScreenBottom / Zoom;
}

glm::mat4* Ui::Projection()
{
    return &s_Projection;
}

glm::vec2 Ui::FromScreen(const glm::vec2& centred)
{
    return centred / Zoom;
}

int Ui::LineCount(const std::string& text, float scale, float width)
{
    int lines = 0;
    std::string line;
    size_t start = 0;
    while (start < text.size())
    {
        size_t end = text.find(' ', start);
        if (end == std::string::npos)
            end = text.size();
        const std::string word = text.substr(start, end - start);
        const std::string longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && TextWidth(longer, scale) > width)
        {
            ++lines;
            line = word;
        }
        else
            line = longer;
        start = end + 1;
    }
    return line.empty() ? lines : lines + 1;
}

void Ui::Destroy()
{
    delete s_Shapes;
    s_Shapes = nullptr;
}

void Ui::Tick()
{
    ++s_Frame;
    if (s_ToastFramesLeft > 0)
        --s_ToastFramesLeft;
}

unsigned int Ui::Frame()
{
    return s_Frame;
}

ShapeBatch& Ui::Shapes()
{
    return *s_Shapes;
}

void Ui::FlushShapes()
{
    s_Shapes->Render(s_Projection);
}

void Ui::FlushShapes(const glm::mat4& projection)
{
    s_Shapes->Render(projection);
}

float Ui::TextWidth(const std::string& text, float scale)
{
    return Map::m_Font.MeasureText(text, scale);
}

glm::vec2 Ui::Text(const std::string& text, const glm::vec2& position, float scale, const glm::vec3& color, int align,
                   float maxWidth)
{
    return Map::m_Font.AddTextToBatch(text, position, scale, color, align, maxWidth);
}

#ifdef COMPANION_LOG_CARDS
void Ui::LogHints(const std::string& shown, const std::string& wanted)
{
    static std::string last;
    if (last == shown + wanted)
        return;
    last = shown + wanted;
    printf("HINTS\t%s\t%s\n", shown.c_str(), wanted.c_str());
    fflush(stdout);
}
#endif

void Ui::Footer(const std::vector<Hint>& allHints, const std::string& allContext)
{
    const float bottom = Bottom();
    const float top = bottom + FooterHeight;
    const float centerY = bottom + FooterHeight * 0.5f;
    const float baseline = centerY - CapHeightPerScale * HintScale * 0.5f;

    Shapes().AddRect(Left(), bottom, Right(), top, Colors::Bar);
    Shapes().AddRect(Left(), top, Right(), top + 1.0f, Colors::Hairline);

    // With a big zoom not everything fits: the name on the left goes first, then the hints that matter least.
    std::vector<Hint> hints = allHints;
    std::string context = allContext;
    const auto hintsWidth = [&]()
    {
        float width = 0.0f;
        for (const Hint& hint : hints)
        {
            width += TextWidth(hint.label, HintScale) + 7.0f + 16.0f;
            for (const std::string& button : ButtonNames(hint.buttons))
                width += CapWidth(button) + 4.0f;
        }
        return width;
    };
    const float room = Right() - Left() - 44.0f;
    while (hints.size() > 1 && hintsWidth() > room)
    {
        size_t drop = 0;
        for (size_t i = 1; i < hints.size(); ++i)
            if (hints[i].keep < hints[drop].keep)
                drop = i;
        hints.erase(hints.begin() + drop);
    }
#ifdef BOTW_COMPANION
    // The name of what is under the aim comes before the hints that matter least (0.2.19: the stick's)
    for (size_t i = 0; i < hints.size() && !context.empty();)
        if (hints[i].keep == 0 && TextWidth(context, HintScale) > room - hintsWidth() - 24.0f)
            hints.erase(hints.begin() + i);
        else
            ++i;
#endif
#ifdef COMPANION_LOG_CARDS
    std::string shown, wanted; // the simulator's check of the buttons against the footer
    for (const Hint& hint : hints) shown += hint.buttons + "=" + hint.label + "|";
    for (const Hint& hint : allHints) wanted += hint.buttons + "=" + hint.label + "|";
    LogHints(shown, wanted);
#endif
#ifdef BOTW_COMPANION
    // The name is cut with "..." in the room the hints leave, and goes only when a few letters would not fit
    // (0.2.8: it went whole)
    const float contextRoom = room - hintsWidth() - 24.0f;
    if (!context.empty() && TextWidth(context, HintScale) > contextRoom)
    {
        while (!context.empty() && TextWidth(context + "...", HintScale) > contextRoom)
        {
            context.pop_back();
            while (!context.empty() && (static_cast<unsigned char>(context.back()) & 0xC0) == 0x80)
                context.pop_back(); // the rest of a letter of more than one byte
        }
        context = context.size() >= 4 ? context + "..." : std::string();
    }
#else
    if (!context.empty() && hintsWidth() + TextWidth(context, HintScale) + 24.0f > room)
        context.clear();
#endif

    float x = Right() - 22.0f;
    for (std::vector<Hint>::const_reverse_iterator hint = hints.rbegin(); hint != hints.rend(); ++hint)
    {
        x -= TextWidth(hint->label, HintScale);
        Text(hint->label, glm::vec2(x, baseline), HintScale, Colors::Text);
        x -= 7.0f;

        const std::vector<std::string> buttons = ButtonNames(hint->buttons);
        for (std::vector<std::string>::const_reverse_iterator button = buttons.rbegin(); button != buttons.rend(); ++button)
        {
            x -= CapWidth(*button);
            DrawCap(*button, x, centerY);
            x -= 4.0f;
        }
        x -= 16.0f;
    }

    if (!context.empty())
        Text(context, glm::vec2(Left() + 22.0f, baseline), HintScale, Colors::TextDim);
}

float Ui::Chip(const std::string& text, float x, float top, bool anchorRight, const glm::vec3* dotColor)
{
    return SwitchStyle::Chip(Shapes(), Map::m_Font, text, x, top, anchorRight, Colors::Bar, dotColor);
}

void Ui::Toast(const std::string& text, bool warning)
{
    s_Toast = text;
    s_ToastWarning = warning;
    s_ToastFramesLeft = ToastFrames;
}

bool Ui::CurrentToast(std::string& text, bool& warning)
{
    if (s_ToastFramesLeft <= 0 || s_Toast.empty())
        return false;
    text = s_Toast;
    warning = s_ToastWarning;
    return true;
}

void Ui::DrawToast()
{
    if (s_ToastFramesLeft <= 0 || s_Toast.empty())
        return;
    constexpr float Height = 36.0f;
    constexpr float Scale = 0.38f;
    const float width = TextWidth(s_Toast, Scale) + 58.0f;
    const float bottom = Bottom() + FooterHeight + 14.0f;
    const float centerY = bottom + Height * 0.5f;
    // Centred on the part of the screen the panel does not cover (the shift is in screen pixels).
    const float centerX = Map::m_ViewShift / Zoom;

    Shapes().AddRoundedRect(centerX - width * 0.5f, bottom, centerX + width * 0.5f, bottom + Height, Height * 0.5f,
                            glm::vec4(0.02f, 0.03f, 0.04f, 0.92f));
    Shapes().AddCircle(glm::vec2(centerX - width * 0.5f + 22.0f, centerY), 5.0f,
                       WithAlpha(s_ToastWarning ? Colors::Warn : Colors::Good, 1.0f));
    Text(s_Toast, glm::vec2(centerX - width * 0.5f + 36.0f, centerY - CapHeightPerScale * Scale * 0.5f), Scale, Colors::Text);
}

float Ui::PanelLeft()
{
    return Left() + PanelMargin;
}

float Ui::PanelInner()
{
    return PanelWidth - PanelMargin * 2.0f;
}

void Ui::PanelBackground()
{
    Shapes().AddRect(Left(), Bottom(), Left() + PanelWidth, Top(), Colors::Panel);
    Shapes().AddRect(Left() + PanelWidth, Bottom(), Left() + PanelWidth + 1.0f, Top(), Colors::Hairline);
    SwitchStyle::PanelFrame(Shapes(), Left(), Bottom() + FooterHeight, Left() + PanelWidth, Top(), 7.0f);
}

void Ui::ProgressBar(float left, float bottom, float width, float height, float fraction, const glm::vec3& color)
{
    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
    const float radius = height * 0.5f;
    Shapes().AddRoundedRect(left, bottom, left + width, bottom + height, radius, Colors::Track);
    // Something found always shows, even one in nine hundred.
    float filled = width * fraction;
    if (fraction > 0.0f && filled < height)
        filled = height;
    if (filled > 0.0f)
        Shapes().AddRoundedRect(left, bottom, left + filled, bottom + height, radius, WithAlpha(color, 1.0f));
}

float Ui::CardHeader(TexturedQuad* icon, float iconHeight, const std::string& plainTitle, const std::string& subtitle)
{
    const std::string title = SwitchStyle::Title(Map::m_Font, plainTitle);
    const float left = PanelLeft();
    const float top = Top();
    float textLeft = left;
    if (icon && icon->m_Texture && icon->m_Texture->m_Height > 0)
    {
        icon->m_ProjectionMatrix = Projection();
        icon->m_ViewMatrix = nullptr;
        icon->m_Scale = iconHeight / static_cast<float>(icon->m_Texture->m_Height);
        icon->m_Position = glm::vec2(left + 22.0f, top - 56.0f);
        textLeft = left + 56.0f;
    }
    const float titleWidth = PanelInner() - (textLeft - left);
#ifdef COMPANION_LOG_CARDS
    if (TextWidth(title, 0.50f) > titleWidth)
        printf("TITLEOVER\t%.1f\t%.1f\t%s\n", TextWidth(title, 0.50f), titleWidth, plainTitle.c_str());
#endif
    if (subtitle.empty())
        Text(title, glm::vec2(textLeft, top - 66.0f), 0.50f, Colors::Text, ALIGN_LEFT, titleWidth);
    else
    {
        Text(title, glm::vec2(textLeft, top - 56.0f), 0.50f, Colors::Text, ALIGN_LEFT, titleWidth);
        Text(subtitle, glm::vec2(textLeft, top - 80.0f), SubtitleText, Colors::Accent);
    }
    return HeaderLine(left, top - 100.0f, top - 120.0f);
}

float Ui::CardHeaderNamed(TexturedQuad* icon, float iconHeight, const std::string& plainType, const std::string& name,
                          const std::string& rank)
{
    if (name.empty())
        return CardHeader(icon, iconHeight, plainType, rank);
    const std::string type = SwitchStyle::Title(Map::m_Font, plainType);
    const float left = PanelLeft();
    const float top = Top();
    float textLeft = left;
    if (icon && icon->m_Texture && icon->m_Texture->m_Height > 0)
    {
        icon->m_ProjectionMatrix = Projection();
        icon->m_ViewMatrix = nullptr;
        icon->m_Scale = iconHeight / static_cast<float>(icon->m_Texture->m_Height);
        icon->m_Position = glm::vec2(left + 22.0f, top - 62.0f);
        textLeft = left + 56.0f;
    }
    const float width = PanelInner() - (textLeft - left);
    const float rankWidth = rank.empty() ? 0.0f : TextWidth(rank, SmallText) + 12.0f;
    Text(type, glm::vec2(textLeft, top - 46.0f), 0.44f, Colors::Text, ALIGN_LEFT, width - rankWidth);
    if (!rank.empty())
        Text(rank, glm::vec2(left + PanelInner(), top - 46.0f), SmallText, Colors::Accent, ALIGN_RIGHT);
    const glm::vec2 size = Text(name, glm::vec2(textLeft, top - 78.0f), 0.50f, Colors::Gold, ALIGN_LEFT, width);
    const float lastBaseline = top - 78.0f - size.y;
    const float line = lastBaseline - 18.0f;
    return HeaderLine(left, line, line - 18.0f);
}

float Ui::CardPicture(TexturedQuad* picture, float top)
{
    const float left = PanelLeft(), box = 88.0f, inner = 76.0f;
    Shapes().AddRoundedRect(left, top - box, left + box, top, SwitchStyle::Corner(10.0f), SwitchStyle::Lift(0.06f));
    picture->m_ProjectionMatrix = Projection();
    picture->m_ViewMatrix = nullptr;
    picture->m_Scale = inner / static_cast<float>(std::max(picture->m_Texture->m_Width, picture->m_Texture->m_Height));
    picture->m_Position = glm::vec2(left + box * 0.5f, top - box * 0.5f);
    return top - box - 14.0f;
}

size_t Ui::CardBegin()
{
    if (!CardBlock)
        PanelBackground();
    return Shapes().Mark();
}

float Ui::CardEnd(size_t mark, float contentBottom)
{
    if (!CardBlock)
        return contentBottom;
    if (s_HeaderLinePending)
    {
        s_HeaderLinePending = false;
        if (contentBottom < s_HeaderBodyTop - 0.5f) // a body: the line between it and the header
            Shapes().AddRect(s_HeaderLineLeft, s_HeaderLineY - 1.0f, s_HeaderLineLeft + PanelInner(), s_HeaderLineY,
                             Colors::Hairline);
        else // none: the block's edge a little under where the line was, the header in its middle
            contentBottom = s_HeaderLineY + 4.0f;
    }
    const size_t from = Shapes().Mark();
    if (from < mark)
        return contentBottom; // the shapes were drawn in between: nothing left to go under
    // The block: the column cut a little under the content
    const float bottom = CardBottom(contentBottom);
    Shapes().AddRect(Left(), bottom, Left() + PanelWidth, Top(), Colors::Panel);
    Shapes().AddRect(Left() + PanelWidth, bottom, Left() + PanelWidth + 1.0f, Top(), Colors::Hairline);
    Shapes().AddRect(Left(), bottom - 1.0f, Left() + PanelWidth + 1.0f, bottom, Colors::Hairline);
    SwitchStyle::PanelFrame(Shapes(), Left(), bottom, Left() + PanelWidth, Top(), 7.0f);
    Shapes().MoveUnder(mark, from);
    return contentBottom;
}

float Ui::CardBottom(float contentBottom)
{
    if (!CardBlock)
        return Bottom();
    return std::max(contentBottom - 20.0f, Bottom() + FooterHeight + 8.0f);
}

float Ui::CardContentLimit()
{
    if (!CardBlock)
        return Bottom() + FooterHeight + 16.0f + CapHeightPerScale * SmallText;
    return Bottom() + FooterHeight + 20.0f;
}

float Ui::MasterModeRow(float top)
{
    const float after = StatusRow(top, Localization::Get(Localization::Text::OnlyInMasterMode), SwitchStyle::MasterColor);
    SwitchStyle::MasterMark(Shapes(), glm::vec2(PanelLeft() + 8.0f, top - CapHeightPerScale * CardText + 16.25f * CardText), 9.5f);
    return after;
}

float Ui::StatusRow(float top, const std::string& text, const glm::vec3& dotColor, bool filled)
{
    const float left = PanelLeft();
    const float baseline = top - CapHeightPerScale * CardText;
    const glm::vec2 center(left + 7.0f, baseline + 16.25f * CardText);
    if (filled)
        Shapes().AddCircle(center, 5.5f, WithAlpha(dotColor, 1.0f));
    else
        Shapes().AddRing(center, 3.5f, 5.5f, WithAlpha(dotColor, 1.0f));
#ifdef COMPANION_LOG_CARDS
    if (TextWidth(text, CardText) > PanelInner() - 24.0f)
        printf("ROWOVER\t%.1f\t%.1f\t%s\n", TextWidth(text, CardText), PanelInner() - 24.0f, text.c_str());
#endif
#ifdef BOTW_COMPANION
    // Wrapped inside the panel (0.2.8: "Not available yet: something else first" went 18 past its edge)
    const glm::vec2 size = Text(text, glm::vec2(left + 24.0f, baseline), CardText, Colors::Text, ALIGN_LEFT,
                                PanelInner() - 24.0f);
    return top - 10.0f - 50.0f * CardText - size.y;
#else
    Text(text, glm::vec2(left + 24.0f, baseline), CardText, Colors::Text);
    return top - 10.0f - 50.0f * CardText;
#endif
}

float Ui::Paragraph(float top, const std::string& text, float scale, const glm::vec3& color)
{
    // The font breaks lines every 50 pixels (at scale 1) and reports the height of the extra lines.
    const glm::vec2 size = Text(text, glm::vec2(PanelLeft(), top - CapHeightPerScale * scale), scale, color, ALIGN_LEFT, PanelInner());
    return top - size.y - 50.0f * scale;
}

float Ui::PictureRow(TexturedQuad* picture, float top, const std::string& name)
{
    const float left = PanelLeft(), box = 48.0f, inner = 42.0f, textLeft = left + box + 12.0f;
    Shapes().AddRoundedRect(left, top - box, left + box, top, SwitchStyle::Corner(8.0f), SwitchStyle::Lift(0.06f));
    if (picture != nullptr && picture->m_Texture && picture->m_Texture->m_Height > 0)
    {
        picture->m_ProjectionMatrix = Projection();
        picture->m_ViewMatrix = nullptr;
        picture->m_Scale = inner / static_cast<float>(std::max(picture->m_Texture->m_Width, picture->m_Texture->m_Height));
        picture->m_Position = glm::vec2(left + box * 0.5f, top - box * 0.5f);
    }
#ifdef COMPANION_LOG_CARDS
    if (TextWidth(name, CardText) > PanelInner() - box - 12.0f)
        printf("ROWOVER\t%.1f\t%.1f\t%s\n", TextWidth(name, CardText), PanelInner() - box - 12.0f, name.c_str());
#endif
    Text(name, glm::vec2(textLeft, top - box * 0.5f - CapHeightPerScale * CardText * 0.5f), CardText, Colors::Text);
    return top - box - 6.0f;
}
float Ui::PictureAndName(TexturedQuad* picture, float top, const std::string& name)
{
    const float left = PanelLeft(), box = 88.0f;
    const float next = CardPicture(picture, top);
    // The name beside it, in the middle of the box's height when it is short
    const float textLeft = left + box + 16.0f, width = PanelInner() - box - 16.0f, scale = 0.46f;
    const int lines = std::max(1, std::min(3, LineCount(name, scale, width)));
#ifdef COMPANION_LOG_CARDS
    if (LineCount(name, scale, width) > 2)
        printf("PICNAME\t%d\t%s\n", LineCount(name, scale, width), name.c_str());
#endif
    const float lineH = 50.0f * scale;
    const float baseline = top - box * 0.5f + lines * lineH * 0.5f - CapHeightPerScale * scale;
    Text(name, glm::vec2(textLeft, baseline), scale, Colors::Gold, ALIGN_LEFT, width);
    return next;
}

float Ui::Note(float top, const std::string& text)
{
    const float left = PanelLeft(), baseline = top - 30.0f, indent = 14.0f;
    const glm::vec2 size = Text(text, glm::vec2(left + indent, baseline), CardText, Colors::Text, ALIGN_LEFT, PanelInner() - indent);
    Shapes().AddRoundedRect(left, baseline - size.y - 5.0f, left + 4.0f, baseline + 18.0f, 2.0f, WithAlpha(Colors::Warn, 1.0f));
    return baseline - size.y - 20.0f;
}

void Ui::Coordinates(const glm::vec2& mapPosition)
{
    const int gameX = static_cast<int>(mapPosition.x / 0.25f);
    const int gameZ = static_cast<int>(-mapPosition.y / 0.25f);
    Text("X " + std::to_string(gameX) + "   Z " + std::to_string(gameZ),
         glm::vec2(PanelLeft(), Bottom() + FooterHeight + 16.0f), SmallText, Colors::TextDim);
}
