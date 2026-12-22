#include "SwitchStyle.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

#include "Graphics/Font.h"
#include "Graphics/ShapeBatch.h"

namespace
{
    std::string Utf8(uint32_t cp)
    {
        return std::string{static_cast<char>(0xE0 | (cp >> 12)), static_cast<char>(0x80 | ((cp >> 6) & 0x3F)),
                           static_cast<char>(0x80 | (cp & 0x3F))};
    }

    constexpr float ChipScale = 0.34f;
    constexpr float ChipDotSpace = 16.0f;
    constexpr float ChipMarkSpace = 24.0f;
}

void SwitchStyle::SelectionFrame(ShapeBatch& shapes, float left, float bottom, float right, float top, float radius,
                                 unsigned int frame, const glm::vec3& gap, float outset, float thickness)
{
#ifdef COMPANION_LOG_CARDS
    const float pulse = 1.0f; // still, for the simulator to compare pictures
#else
    const float pulse = 0.80f + 0.20f * std::sin(static_cast<float>(frame) * 0.10f);
#endif
#ifdef BOTW_COMPANION
    (void)radius;
    (void)gap;
    (void)thickness;
    const float l = left - outset * 0.5f, b = bottom - outset * 0.5f, r = right + outset * 0.5f, t = top + outset * 0.5f;
    const float length = std::min(18.0f, (t - b) * 0.36f), width = 2.5f;
    const auto bar = [&](float x0, float y0, float x1, float y1)
    {
        for (float glow : {6.0f, 4.0f, 2.0f})
            shapes.AddRoundedRect(x0 - glow, y0 - glow, x1 + glow, y1 + glow, glow, glm::vec4(Cyan, 0.09f * pulse));
        shapes.AddRect(x0, y0, x1, y1, glm::vec4(Cyan * pulse, 1.0f));
    };
    for (bool onRight : {false, true})
    {
        const float x = onRight ? r - length : l, edge = onRight ? r - width : l;
        bar(x, t - width, x + length, t);
        bar(x, b, x + length, b + width);
        bar(edge, t - length, edge + width, t);
        bar(edge, b, edge + width, b + length);
    }
#else
    const float inner = outset - thickness;
    shapes.AddRoundedRect(left - outset, bottom - outset, right + outset, top + outset, radius + outset,
                          glm::vec4(Cyan * pulse, 1.0f));
    shapes.AddRoundedRect(left - inner, bottom - inner, right + inner, top + inner, radius + inner, glm::vec4(gap, 1.0f));
#endif
}

void SwitchStyle::PanelFrame(ShapeBatch& shapes, float left, float bottom, float right, float top, float inset)
{
#ifdef BOTW_COMPANION
    const glm::vec4 line(TextColor, 0.17f), mark(TextColor, 0.70f);
    const float l = left + inset, b = bottom + inset, r = right - inset, t = top - inset;
    const float width = 1.0f, length = 14.0f, markWidth = 2.0f;
    shapes.AddRect(l, t - width, r, t, line);
    shapes.AddRect(l, b, r, b + width, line);
    shapes.AddRect(l, b, l + width, t, line);
    shapes.AddRect(r - width, b, r, t, line);
    for (bool onRight : {false, true})
    {
        const float x = onRight ? r - length : l, edge = onRight ? r - markWidth : l;
        shapes.AddRect(x, t - markWidth, x + length, t, mark);
        shapes.AddRect(x, b, x + length, b + markWidth, mark);
        shapes.AddRect(edge, t - length, edge + markWidth, t, mark);
        shapes.AddRect(edge, b, edge + markWidth, b + length, mark);
    }
#else
    (void)shapes;
    (void)left;
    (void)bottom;
    (void)right;
    (void)top;
    (void)inset;
#endif
}

void SwitchStyle::BarLine(ShapeBatch& shapes, float left, float right, float y)
{
#ifdef BOTW_COMPANION
    shapes.AddRect(left, y - 4.0f, right, y - 3.0f, glm::vec4(TextColor, 0.10f));
#else
    (void)shapes;
    (void)left;
    (void)right;
    (void)y;
#endif
}

std::string SwitchStyle::Title(Font& font, const std::string& text)
{
#ifdef BOTW_COMPANION
    std::string title;
    for (char c : text)
    {
        // The space stays, so that a long title still breaks there; so does what is not ASCII (more than one byte)
        const unsigned char byte = static_cast<unsigned char>(c);
        const bool letter = byte > ' ' && byte < 0x80 && font.HasTitleLetter(c);
        title += letter ? Utf8(Font::TitleBase + byte) : std::string(1, c);
    }
    return title;
#else
    (void)font;
    return text;
#endif
}

void SwitchStyle::Toggle(ShapeBatch& shapes, float right, float top, bool on)
{
    const float w = ToggleWidth, h = ToggleHeight;
    shapes.AddRoundedRect(right - w, top - h, right, top, h * 0.5f, on ? glm::vec4(Cyan, 1.0f) : TrackOff);
    shapes.AddCircle(glm::vec2(on ? right - h * 0.5f : right - w + h * 0.5f, top - h * 0.5f), h * 0.5f - 2.5f,
                     glm::vec4(1.0f));
}

void SwitchStyle::TabMark(ShapeBatch& shapes, float left, float right, float baseline)
{
#ifdef BOTW_COMPANION
    // A thinner line, with a diamond in the middle
    const float x = (left + right) * 0.5f, y = baseline - 9.0f;
    shapes.AddRect(left, y - 0.75f, right, y + 0.75f, glm::vec4(Gold, 0.9f));
    for (int i = 0; i < 4; ++i)
        shapes.AddRect(x - 4.0f + i, y - 0.5f - i, x + 4.0f - i, y + 0.5f + i, glm::vec4(Gold, 1.0f));
#else
    shapes.AddRect(left, baseline - 10.0f, right, baseline - 8.0f, glm::vec4(Gold, 1.0f));
#endif
}

glm::vec3 SwitchStyle::TabTitleColor(bool active)
{
    return active ? Gold : TextDim;
}

std::string SwitchStyle::ButtonGlyphs(Font& font, const std::string& name)
{
    static const struct { const char* name; uint32_t first, second; } symbols[] = {
        {"A", 0xE0E0, 0}, {"B", 0xE0E1, 0}, {"X", 0xE0E2, 0}, {"Y", 0xE0E3, 0}, {"L", 0xE0E4, 0}, {"R", 0xE0E5, 0},
        {"ZL", 0xE0E6, 0}, {"ZR", 0xE0E7, 0}, {"+", 0xE0EF, 0}, {"-", 0xE0F0, 0}, {"<", 0xE0ED, 0}, {">", 0xE0EE, 0},
        {"LS", 0xE104, 0}, // the left stick pressed
        {"Up/Down", 0xE0EB, 0xE0EC}, {"Left/Right", 0xE0ED, 0xE0EE}
    };
    for (const auto& symbol : symbols)
    {
        if (name != symbol.name)
            continue;
        if (!font.HasGlyph(symbol.first) || (symbol.second && !font.HasGlyph(symbol.second)))
            return std::string();
        return Utf8(symbol.first) + (symbol.second ? Utf8(symbol.second) : std::string());
    }
    return std::string();
}

float SwitchStyle::GlyphScale(Font& font, float height)
{
    const glm::vec2 extent = font.GlyphTopBottom(0xE0E0, 1.0f); // the A
    return extent.x - extent.y > 0.0f ? height / (extent.x - extent.y) : 0.5f;
}

float SwitchStyle::GlyphBaseline(Font& font, float scale, float centerY)
{
    const glm::vec2 extent = font.GlyphTopBottom(0xE0E0, scale);
    return centerY - (extent.x + extent.y) * 0.5f;
}

float SwitchStyle::CapHeight(Font& font, float scale)
{
    return font.GlyphTopBottom('H', scale).x;
}

float SwitchStyle::ChipWidth(Font& font, const std::string& text, bool dot, bool masterMode)
{
    return font.MeasureText(text, ChipScale) + 28.0f + (dot ? ChipDotSpace : 0.0f) + (masterMode ? ChipMarkSpace : 0.0f);
}

float SwitchStyle::Chip(ShapeBatch& shapes, Font& font, const std::string& text, float x, float top, bool anchorRight,
                        const glm::vec4& background, const glm::vec3* dotColor, bool masterMode)
{
    const float markSpace = masterMode ? ChipMarkSpace : 0.0f;
    const float dotSpace = markSpace + (dotColor ? ChipDotSpace : 0.0f);
    const float width = ChipWidth(font, text, dotColor != nullptr, masterMode);
    const float left = anchorRight ? x - width : x;
    const float centerY = top - ChipHeight * 0.5f;
    shapes.AddRoundedRect(left, top - ChipHeight, left + width, top, ChipHeight * 0.5f, background);
    if (masterMode)
        MasterMark(shapes, glm::vec2(left + 19.0f, centerY), 10.0f);
    if (dotColor)
        shapes.AddCircle(glm::vec2(left + 18.0f + markSpace, centerY), 5.0f, glm::vec4(*dotColor, 1.0f));
    font.AddTextToBatch(text, glm::vec2(left + 14.0f + dotSpace, centerY - CapHeight(font, ChipScale) * 0.5f), ChipScale,
                        TextColor);
    return width;
}

void SwitchStyle::MasterMark(ShapeBatch& shapes, const glm::vec2& center, float radius)
{
    shapes.AddCircle(center, radius, glm::vec4(glm::vec3(Background), 0.85f));
    shapes.AddCircle(center, radius - 1.2f, glm::vec4(MasterColor, 1.0f));
    // The three triangles in one of side 2 * w, its middle a little over that of the disc
    const float w = (radius - 1.2f) * 0.74f, h = w * 0.87f;
    const glm::vec2 top(center.x, center.y + h * 1.12f), left(center.x - w, top.y - 2.0f * h), right(center.x + w, left.y);
    const glm::vec2 midLeft = (top + left) * 0.5f, midRight = (top + right) * 0.5f, base = (left + right) * 0.5f;
    const glm::vec4 color(TextColor, 1.0f);
    shapes.AddTriangle(midLeft, midRight, top, color);
    shapes.AddTriangle(left, base, midLeft, color);
    shapes.AddTriangle(base, right, midRight, color);
}

std::string SwitchStyle::SaveDate(uint32_t seconds)
{
    if (seconds == 0)
        return std::string();
    // The game writes its local time as if it were UTC
    const time_t t = static_cast<time_t>(seconds);
    struct tm parts;
    if (!gmtime_r(&t, &parts))
        return std::string();
    char text[32];
    std::snprintf(text, sizeof(text), "%02d/%02d %02d:%02d", parts.tm_mday, parts.tm_mon + 1, parts.tm_hour, parts.tm_min);
    return text;
}

std::string SwitchStyle::SourceText(Source source, uint32_t saveTime, bool masterMode, bool brief, glm::vec3& dotColor,
                                    bool& hasDot)
{
    hasDot = source != Source::Save;
    const std::string mode = !masterMode ? "" : brief ? "Master \xC2\xB7 " : "Master Mode \xC2\xB7 ";
    if (source == Source::Live)
    {
        dotColor = Good;
        return mode + (brief || masterMode ? "Live" : "Live from the game");
    }
    if (source == Source::Copy)
        dotColor = Warn;
    const std::string date = SaveDate(saveTime);
    const std::string label = source == Source::Copy ? "Save copy" : "Save";
    if (date.empty())
        return mode + label;
    return mode + (brief ? date : label + " \xC2\xB7 " + date);
}
