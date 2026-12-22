#pragma once

#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/mat4x4.hpp>

class ShapeBatch;
class TexturedQuad;

// The shared look of the interface: colours, the left panel, the bottom bar with button hints,
// chips, toasts and the pieces of an object card. Everything is in screen pixels, origin at the centre.
namespace Ui
{
    constexpr float FooterHeight = 46.0f;
    constexpr float PanelWidth = 380.0f; // legend and cards
    constexpr float PanelMargin = 24.0f;

    // The interface is drawn on a virtual screen Zoom times smaller than the 1280x720 one and stretched to it, so text,
    // icons and panels grow together over the map, which keeps its size. UNEXPLORED_ZOOM 1 is the size up to zayr21;
    // 1.15 chosen by the user on 26/11 from screenshots at 1.15 and 1.25.
#ifndef UNEXPLORED_ZOOM
#define UNEXPLORED_ZOOM 1.15f
#endif
    constexpr float Zoom = UNEXPLORED_ZOOM;
    // The smallest text of the panels over the map: the names in the legend's cells, the coordinates and a card's
    // subtitle (0.32 when this is less). 0.36 is about 18 px on the screen at the zoom 1.15, the size of the footer's
    // hints and the study's minimum for the 7" handheld screen; chosen by the user on 03/12 over 0.30 (up to 0.2.5)
    // and 0.34.
#ifndef COMPANION_SMALL_TEXT
#define COMPANION_SMALL_TEXT 0.36f
#endif
    constexpr float SmallText = COMPANION_SMALL_TEXT;
    constexpr float SubtitleText = SmallText > 0.32f ? SmallText : 0.32f;
    // A card's lines and paragraphs, its smaller text (a quest's description) and a Korok's hint.
    constexpr float CardText = 0.40f;
    constexpr float CardSmall = 0.36f;
    constexpr float KorokText = 0.42f;
    // The map's cards. In the BotW Companion a card is a block as tall as what it shows, the name in the header under
    // the type, with no coordinates (chosen by the user on 03/12, "prefiro bloco", over a column of the screen's
    // height; the coordinates out the same day). BotW Unexplored keeps the column, the name under the header and the
    // coordinates at its bottom.
#ifdef BOTW_COMPANION
    constexpr bool CardBlock = true;
#else
    constexpr bool CardBlock = false;
#endif
    // How small a Korok's photo can get so that a long hint fits
    constexpr float KorokMinPhoto = CardBlock ? 90.0f : 120.0f;
    // Edges of the virtual screen, origin at the centre (the screen's edges divided by the zoom).
    float Left();
    float Right();
    // The top of the panels: the screen's, less what the BotW Companion's header takes (SetTopInset).
    float Top();
    float Bottom();
    void SetTopInset(float screenPixels);
    // The projection of the virtual screen, for the matrices of the font and of the images of the interface.
    glm::mat4* Projection();
    // A point of the real screen (pixels, origin at the centre, y up) on the virtual one: for touches.
    glm::vec2 FromScreen(const glm::vec2& centred);
    // Lines a text takes when wrapped to `width`, as the font breaks them.
    int LineCount(const std::string& text, float scale, float width);

    namespace Colors
    {
        extern const glm::vec4 Panel;
        extern const glm::vec4 Bar;
        extern const glm::vec4 Hairline;
        extern const glm::vec4 RowOn;
        extern const glm::vec4 RowOff;
        extern const glm::vec4 Track;
        extern const glm::vec3 Text;
        extern const glm::vec3 TextDim;
        extern const glm::vec3 Accent;
        extern const glm::vec3 Gold;
        extern const glm::vec3 Good;
        extern const glm::vec3 Warn;
    }

    void Init();
    void Destroy();
    void Tick(); // once per frame
    unsigned int Frame();

    ShapeBatch& Shapes();
    void FlushShapes(); // draws the shapes added so far
    void FlushShapes(const glm::mat4& projection); // the same with another projection (the map's)

    float TextWidth(const std::string& text, float scale);
    glm::vec2 Text(const std::string& text, const glm::vec2& position, float scale, const glm::vec3& color,
                   int align = 0, float maxWidth = -1.0f);

    // One hint of the bottom bar: the buttons (names separated by spaces, e.g. "ZL ZR") and what they do.
    struct Hint
    {
        std::string buttons;
        std::string label;
        int keep = 1; // when the bar has no room for every hint, the lowest go first
    };
    void Footer(const std::vector<Hint>& hints, const std::string& context);
#ifdef COMPANION_LOG_CARDS
    // The simulator only: the labels a footer shows and those it would with room for all, printed when they change
    void LogHints(const std::string& shown, const std::string& wanted);
#endif

    // A small label with a rounded background. `anchorRight`: x is its right edge. Returns its width.
    float Chip(const std::string& text, float x, float top, bool anchorRight, const glm::vec3* dotColor = nullptr);

    // A message above the bottom bar for a few seconds.
    void Toast(const std::string& text, bool warning = false);
    void DrawToast();
    // The toast being shown (false when none): the BotW Companion draws it over its tabs too.
    bool CurrentToast(std::string& text, bool& warning);

    // Left panel and the common parts of a card.
    float PanelLeft();   // x of the content
    float PanelInner();  // width of the content
    void PanelBackground();
    void ProgressBar(float left, float bottom, float width, float height, float fraction, const glm::vec3& color);
    // The pieces of a card take the y of their top edge and return the top of what comes next.
    // Icon, title and (optional) subtitle with a line below.
    float CardHeader(TexturedQuad* icon, float iconHeight, const std::string& title, const std::string& subtitle);
    // The header of the block: the icon; the type in the title font with the rank ("1 of 3") at its right, and the
    // name under it, gold, wrapped. Without a name, as CardHeader.
    float CardHeaderNamed(TexturedQuad* icon, float iconHeight, const std::string& type, const std::string& name,
                          const std::string& rank);
    // A picture in a box at the left of the panel: a chest's item, as in the game's pouch.
    float CardPicture(TexturedQuad* picture, float top);
    // A card's background. CardBegin draws the column, or marks where the block goes; CardEnd, given where the content
    // ended, puts the block under what was drawn since the mark (its height is known only then). The header's line
    // comes with a body only: without one the block ends under the header, at the bottom CardEnd returns.
    size_t CardBegin();
    float CardEnd(size_t mark, float contentBottom);
    // The bottom of a card whose content ends at `contentBottom`: touches above it are on the card.
    float CardBottom(float contentBottom);
    // How far down a card's content can go: to the coordinates of the column, or to a little over the bottom bar.
    float CardContentLimit();
    // "(dot) text" line; a hollow dot for something still to do.
    float StatusRow(float top, const std::string& text, const glm::vec3& dotColor, bool filled = true);
    // The same with Master Mode's mark: for what only Master Mode has (0.2.20).
    float MasterModeRow(float top);
    // Text wrapped to the width of the panel.
    float Paragraph(float top, const std::string& text, float scale, const glm::vec3& color);
    // A picture in a box on the left and a name beside it, gold (a chest's item, 0.2.3). Returns the y under them.
    float PictureAndName(TexturedQuad* picture, float top, const std::string& name);
    // A line with a small picture in a box and a name beside it, white (a Hinox's weapons, 0.2.14); `picture` may be
    // nullptr: the box stays empty, so the names keep one column.
    float PictureRow(TexturedQuad* picture, float top, const std::string& name);
    // The same with an amber bar beside it, away from the line above: what to do (chosen by the user, 01/12).
    float Note(float top, const std::string& text);
    // "X -672  Z 1513" at the bottom of the panel.
    void Coordinates(const glm::vec2& mapPosition);
}
